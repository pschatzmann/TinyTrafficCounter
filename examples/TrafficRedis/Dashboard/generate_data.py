#!/usr/bin/env python3
"""Fills a Redis database with simulated traffic, to try out the dashboard.

    python3 generate_data.py --redis localhost

The data has the same structure as that of the TrafficRedis sketch: commuters
who drive to the right in the morning and to the left in the evening, and less
traffic at the weekend. Use --prefix to keep it apart from real data.
"""

import argparse
import math
import random
import sys
from collections import Counter, defaultdict
from datetime import datetime, timedelta

import redis

# Key, field and days until the key expires: see kLevels in TrafficStatistics.h
LEVELS = [
    ("minutes:%Y-%m-%d:%H", "%M", 2),
    ("hours:%Y-%m-%d", "%H", 62),
    ("days:%Y-%m", "%d", 800),
    ("months:%Y", "%m", 0),
    ("weekdays:%G-W%V", "%A", 800),
    ("week", "%A-%H", 0),
    ("total", "all", 0),
]


def vehicles_per_minute(time, direction):
    """The average for this time of the day."""
    hour = time.hour + time.minute / 60

    def peak(center, width):
        return math.exp(-(((hour - center) / width) ** 2))

    if time.weekday() >= 5:
        return 0.05 + 1.2 * peak(13, 5)
    morning, evening = (2.2, 0.8) if direction == "ltr" else (0.8, 2.4)
    return (0.05 + 0.7 * peak(13, 5) + morning * peak(7.7, 1.1)
            + evening * peak(17.2, 1.4))


def random_count(average):
    """A random number of vehicles (Poisson distribution)."""
    limit = math.exp(-average)
    count, product = 0, random.random()
    while product > limit:
        count += 1
        product *= random.random()
    return count


def generate(days, now):
    """Returns the hashes, the dates of the weekdays and when keys expire."""
    hashes = defaultdict(Counter)
    dates = defaultdict(set)
    expires = {}
    time = (now - timedelta(days=days)).replace(hour=0, minute=0)
    while time <= now:
        if time.hour == 0 and time.minute == 0:
            day_factor = random.uniform(0.85, 1.15)
        for direction in ("ltr", "rtl"):
            count = random_count(vehicles_per_minute(time, direction) * day_factor)
            if count == 0:
                continue
            for key_format, field, expire_days in LEVELS:
                expire = time + timedelta(days=expire_days)
                if expire_days and expire <= now:
                    continue
                key = time.strftime(key_format)
                hashes[key][f"{time.strftime(field)}:{direction}"] += count
                if expire_days:
                    expires[key] = expire
            dates[time.strftime("dates:%A")].add(time.strftime("%Y-%m-%d"))
        time += timedelta(minutes=1)
    return hashes, dates, expires


def main():
    parser = argparse.ArgumentParser(
        description="Fills a Redis database with simulated traffic")
    parser.add_argument("--redis", default="localhost", help="Redis server")
    parser.add_argument("--redis-port", type=int, default=6379)
    parser.add_argument("--password", help="password of the Redis server")
    parser.add_argument("--prefix", default="traffic", help="prefix of the keys")
    parser.add_argument("--days", type=int, default=400)
    parser.add_argument("--replace", action="store_true",
                        help="delete the existing statistics with this prefix")
    args = parser.parse_args()

    database = redis.Redis(
        host=args.redis, port=args.redis_port, password=args.password,
        decode_responses=True, socket_timeout=10, socket_connect_timeout=5)
    try:
        names = [level[0].split(":")[0] for level in LEVELS] + ["dates"]
        existing = [key for key in database.scan_iter(f"{args.prefix}:*")
                    if key[len(args.prefix) + 1:].split(":")[0] in names]
        if existing and not args.replace:
            sys.exit(f"There are already statistics with the prefix '{args.prefix}'. "
                     "Use another --prefix, or --replace to delete them.")

        now = datetime.now().replace(second=0, microsecond=0)
        hashes, dates, expires = generate(args.days, now)
        pipeline = database.pipeline(transaction=False)
        for key in existing:
            pipeline.delete(key)
        for key, fields in hashes.items():
            pipeline.hset(f"{args.prefix}:{key}", mapping=fields)
        for key, members in dates.items():
            pipeline.sadd(f"{args.prefix}:{key}", *members)
        for key, time in expires.items():
            pipeline.expire(f"{args.prefix}:{key}", time - now)
        pipeline.execute()
    except redis.RedisError as error:
        sys.exit(f"Redis: {error}")
    total = sum(hashes["total"].values())
    print(f"{total} vehicles in {args.days} days, prefix '{args.prefix}'")


if __name__ == "__main__":
    main()
