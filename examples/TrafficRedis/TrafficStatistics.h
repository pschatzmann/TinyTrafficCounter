#pragma once
// Adds the counted vehicles to statistics in a Redis database.

#include <RedisClient.h>
#include <TinyNTP.h>
#include <TinyTrafficCounter.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/**
 * A summarization level. Each level uses Redis hashes with one field per period
 * and direction: this way a single HGETALL provides all values of a chart. The
 * key and the field are strftime() formats.
 */
struct StatisticsLevel {
  const char *key;
  const char *field;
  uint32_t expireDays;  // days after the last change; 0: keep forever
};

/// Remove the levels that you do not need, or change how long they are kept.
static const StatisticsLevel kLevels[] = {
    {"minutes:%Y-%m-%d:%H", "%M", 2},  // 60 minutes of an hour
    {"hours:%Y-%m-%d", "%H", 62},      // 24 hours of a day
    {"days:%Y-%m", "%d", 800},         // the days of a month
    {"months:%Y", "%m", 0},            // 12 months of a year
    {"weekdays:%G-W%V", "%A", 800},    // Monday to Sunday of an ISO week
    {"week", "%A-%H", 0},              // typical week: Monday-00 to Sunday-23
    {"total", "all", 0},               // everything
};

/**
 * Collects the counts per minute in memory and sends them later. So a slow
 * network does not disturb the counting, and the counts are kept while the
 * server can not be reached.
 */
class TrafficStatistics {
 public:
  /// `prefix` is the start of all keys: use a different one for each camera.
  /// `timeZone` is a POSIX time zone, e.g. TZ_EUROPE_ZURICH of TinyNTP.
  TrafficStatistics(RedisClient &redis, const char *prefix, const char *timeZone)
      : redis_(redis), prefix_(prefix), timeZone_(timeZone) {}

  /// Adds a vehicle that was counted at this time (UTC, seconds since 1970).
  /// This is fast: it does not use the network.
  void add(tiny_traffic::TrafficDirection direction, uint32_t utc) {
    const uint32_t minute = utc / 60;
    if (count_ == 0 || (entries_[count_ - 1].minute != minute && count_ < kMax)) {
      entries_[count_].minute = minute;
      entries_[count_].leftToRight = entries_[count_].rightToLeft = 0;
      count_++;
    }
    // If there is no space left, the vehicle is added to the last minute.
    Entry &entry = entries_[count_ - 1];
    if (direction == tiny_traffic::TrafficDirection::LeftToRight) {
      entry.leftToRight++;
    } else {
      entry.rightToLeft++;
    }
  }

  /// Number of minutes that must still be sent.
  int pending() const { return count_; }

  /**
   * Sends the oldest minute. All levels are updated in one transaction, and if
   * it fails, the counts are kept for the next call. They are only counted
   * twice if the connection breaks after the server has executed the
   * transaction, but before its answer arrives.
   */
  bool send() {
    if (count_ == 0) return true;
    const Entry &entry = entries_[0];
    const struct tm local = timeZone_.toLocal((int64_t)entry.minute * 60);

    // All commands are sent at once, without waiting for each answer.
    int commands = 1;
    bool ok = redis_.send("MULTI");
    char key[80], field[24];
    for (const StatisticsLevel &level : kLevels) {
      makeKey(key, level.key, local);
      strftime(field, sizeof(field) - 4, level.field, &local);
      char *direction = field + strlen(field);
      if (ok && entry.leftToRight > 0) {
        strcpy(direction, ":ltr");
        ok = redis_.send("HINCRBY", key, field, (unsigned long)entry.leftToRight);
        commands++;
      }
      if (ok && entry.rightToLeft > 0) {
        strcpy(direction, ":rtl");
        ok = redis_.send("HINCRBY", key, field, (unsigned long)entry.rightToLeft);
        commands++;
      }
      if (ok && level.expireDays > 0) {
        ok = redis_.send("EXPIRE", key, (unsigned long)level.expireDays * 86400UL);
        commands++;
      }
    }
    // The dates of each weekday: divide the typical week by their number to get
    // the average.
    makeKey(key, "dates:%A", local);
    strftime(field, sizeof(field), "%Y-%m-%d", &local);
    if (ok) {
      ok = redis_.send("SADD", key, field);
      commands++;
    }
    if (ok) ok = redis_.send("EXEC");
    if (!ok) return false;  // the connection is closed: nothing was executed
    for (int i = 0; i < commands; i++) redis_.receive();
    if (!redis_.receive().isArray()) return false;  // the answer of EXEC

    count_--;
    memmove(entries_, entries_ + 1, count_ * sizeof(Entry));
    return true;
  }

 private:
  struct Entry {
    uint32_t minute;  // since 1970, UTC
    uint32_t leftToRight;
    uint32_t rightToLeft;
  };
  static const int kMax = 120;

  RedisClient &redis_;
  const char *prefix_;
  tiny_ntp::TinyTimeZone timeZone_;
  Entry entries_[kMax];
  int count_ = 0;

  template <size_t N>
  void makeKey(char (&key)[N], const char *format, const struct tm &local) {
    char name[40];
    strftime(name, sizeof(name), format, &local);
    snprintf(key, N, "%s:%s", prefix_, name);
  }
};
