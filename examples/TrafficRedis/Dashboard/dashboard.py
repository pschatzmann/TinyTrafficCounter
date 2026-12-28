#!/usr/bin/env python3
"""Shows the statistics of the TrafficRedis sketch as a web page.

    pip install -r requirements.txt
    python3 dashboard.py --redis localhost

Then open http://localhost:8080 in the browser. The page is in index.html: it
asks this program for the Redis keys that it needs and draws the charts.
"""

import argparse
import json
import re
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

import redis
from redis.backoff import NoBackoff
from redis.retry import Retry

PAGE = Path(__file__).with_name("index.html")
# The keys that the page may read, without the prefix: see TrafficStatistics.h
VALID_KEY = re.compile(
    r"(minutes|hours|days|months|weekdays|week|total|dates)(:[A-Za-z0-9-]+)*")
MAX_KEYS = 50


def read_statistics(database, prefix, keys):
    """Returns the counts of each key. For the dates of a weekday, this is the
    number of days."""
    pipeline = database.pipeline(transaction=False)
    for key in keys:
        name = f"{prefix}:{key}"
        if key.startswith("dates:"):
            pipeline.scard(name)
        else:
            pipeline.hgetall(name)
    result = {}
    for key, value in zip(keys, pipeline.execute()):
        if isinstance(value, dict):
            value = {field: int(count) for field, count in value.items()}
        result[key] = value
    return result


class Handler(BaseHTTPRequestHandler):
    database = None
    prefix = ""
    server_name = ""

    def do_GET(self):
        url = urlsplit(self.path)
        if url.path == "/":
            self.reply(200, "text/html; charset=utf-8", PAGE.read_bytes())
        elif url.path == "/data":
            self.reply_data(parse_qs(url.query).get("keys", [""])[0].split(","))
        else:
            self.reply(404, "text/plain", b"not found")

    def reply_data(self, keys):
        if len(keys) > MAX_KEYS or not all(map(VALID_KEY.fullmatch, keys)):
            self.reply_json(400, {"error": "invalid keys"})
            return
        try:
            data = read_statistics(self.database, self.prefix, keys)
        except redis.RedisError as error:
            self.reply_json(503, {"error": f"Redis at {self.server_name}: {error}"})
            return
        self.reply_json(200, data)

    def reply_json(self, status, value):
        self.reply(status, "application/json", json.dumps(value).encode())

    def reply(self, status, content_type, content):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(content)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(content)

    def log_message(self, format, *args):
        pass  # no line for every request


def main():
    parser = argparse.ArgumentParser(
        description="Web page with the statistics of the TrafficRedis sketch")
    parser.add_argument("--redis", default="localhost", help="Redis server")
    parser.add_argument("--redis-port", type=int, default=6379)
    parser.add_argument("--password", help="password of the Redis server")
    parser.add_argument("--prefix", default="traffic",
                        help="prefix of the keys, as in the sketch")
    parser.add_argument("--port", type=int, default=8080, help="of the web page")
    parser.add_argument("--listen", default="127.0.0.1",
                        help="0.0.0.0: other computers can open the page as well")
    args = parser.parse_args()

    Handler.prefix = args.prefix
    # No retries: the page asks again anyway, and shows the error meanwhile.
    Handler.database = redis.Redis(
        host=args.redis, port=args.redis_port, password=args.password,
        decode_responses=True, socket_timeout=5, socket_connect_timeout=3,
        retry=Retry(NoBackoff(), 0))
    Handler.server_name = f"{args.redis}:{args.redis_port}"
    try:
        if not Handler.database.exists(f"{args.prefix}:total"):
            print(f"There are no statistics with the prefix '{args.prefix}' yet")
    except redis.RedisError as error:
        print(f"Warning: no data from Redis at {Handler.server_name}: {error}")
    server = ThreadingHTTPServer((args.listen, args.port), Handler)
    print(f"Dashboard: http://localhost:{args.port}  (stop with Ctrl-C)")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
