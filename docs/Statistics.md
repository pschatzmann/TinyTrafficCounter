# Statistics in Redis

The [TrafficRedis](../examples/TrafficRedis) example adds the counted vehicles to statistics in a
[Redis](https://redis.io) database, where any other program can read them. The server can be the official
one, or another microcontroller with [TinyREDIS](https://github.com/pschatzmann/TinyREDIS).

## Dependencies

| Library | Purpose |
|---|---|
| [TinyCamera](https://github.com/pschatzmann/TinyCamera) | The pictures |
| [TinyREDIS](https://github.com/pschatzmann/TinyREDIS) | The database client |
| [TinyNTP](https://github.com/pschatzmann/TinyNTP) | The time from an NTP server, and the time zone with summer time |

Only the example needs them, not the library. Set the WiFi login, `REDIS_HOST`, `timeZone` and the pins of
your camera in the sketch.

## Summarization levels

| Level | Key | Fields | Kept for | Answers |
|---|---|---|---|---|
| Minute | `traffic:minutes:2026-12-28:17` | `00` to `59` | 2 days | What is happening now? |
| Hour | `traffic:hours:2026-12-28` | `00` to `23` | 62 days | When was the rush hour? |
| Day | `traffic:days:2026-12` | `01` to `31` | 800 days | How does this month compare with last year? |
| Month | `traffic:months:2026` | `01` to `12` | forever | How does the traffic develop? |
| Weekday | `traffic:weekdays:2026-W53` | `Monday` to `Sunday` | 800 days | How does this Monday compare with last Monday, or with the same week last year? |
| Typical week | `traffic:week` | `Monday-00` to `Sunday-23` | forever | When is the rush hour on a Monday? |
| Total | `traffic:total` | `all` | forever | How many vehicles in total? |

The weeks are ISO weeks: they start on Monday, and the year is that of the week. So Friday, 2027-01-01 is in
`2026-W53`.

Each key is a hash. The fields exist once per direction, e.g. `17:ltr` (left to right) and `17:rtl`. Periods
without vehicles have no field. One command provides all values of a chart:

```
redis-cli hgetall traffic:hours:2026-12-28
```

The levels are a table in [TrafficStatistics.h](../examples/TrafficRedis/TrafficStatistics.h): remove the
lines that you do not need, or add your own with the formats of `strftime()`. If the server is a
microcontroller, minutes and the typical week need the most memory.

### Averages per weekday

`traffic:week` contains the sums of all weeks. For the average, divide them by the number of days: the set
`traffic:dates:Monday` contains the date of every Monday on which a vehicle was counted. The average number of
vehicles from left to right on Mondays between 17:00 and 18:00 is the first value divided by the second:

```
redis-cli hget traffic:week Monday-17:ltr
redis-cli scard traffic:dates:Monday
```

The sum of the 24 hours of `Monday`, divided in the same way, is the average of a whole Monday.
Days on which the counter was only active for some hours are included as well.

## Dashboard

[Dashboard](../examples/TrafficRedis/Dashboard) shows the statistics as a web page with numbers and charts. It
is a small Python program that runs on your computer and reads the data from the Redis server:

```
cd examples/TrafficRedis/Dashboard
python3 -m venv venv
venv/bin/pip install -r requirements.txt
venv/bin/python dashboard.py --redis 192.168.1.44
```

On Windows, use `venv\Scripts\python` instead of `venv/bin/python`, and the same for `pip`. Then open
http://localhost:8080 in the browser.

- The numbers and charts show the selected day, and its week, month and year. Click an hour to see its minutes.
- The last chart shows the development over the whole year, by day or by week. Click a day or a week to select it.
- The weekdays are compared with the week before, and the typical week shows the average of each hour.
- The page is updated every 30 seconds. All values are also available as tables.
- "Today" is the date of the computer that shows the page. It should have the time zone of the sketch.

To try it without a camera, fill a database with simulated traffic first. `--days` sets the length (default 400):

```
venv/bin/python generate_data.py --redis localhost
```

If there are already statistics, the program stops: use another `--prefix`, or `--replace` to delete them. Do
not mix the simulated data with real counts.

| Option | Default | Meaning |
|---|---|---|
| `--redis`, `--redis-port` | `localhost`, 6379 | The Redis server |
| `--password` | | The password of the Redis server |
| `--prefix` | `traffic` | The prefix of the keys, as in the sketch |
| `--port` | 8080 | The port of the web page |
| `--listen` | `127.0.0.1` | `0.0.0.0` makes the page available to other computers. It has no login, so do this only in a network that you trust. |

The names of the directions are at the start of the script in
[index.html](../examples/TrafficRedis/Dashboard/index.html): replace them with those of your road. Reload the page
after a change; the program does not need to be restarted.

The dashboard needs the levels of the table above: a chart without its level stays empty.

## How it works

- The callback only adds the vehicle to the current minute in memory. The network is used later, when there
  is no vehicle in the picture, because no pictures are analysed in the meantime.
- All levels of a minute are updated in one transaction, so they always match.
- If the server can not be reached, up to 120 minutes with vehicles are kept in memory and sent later. After
  that the vehicles are added to the last of them: no vehicle is lost, but its time is wrong. The memory is
  lost if the microcontroller is restarted.
- Each attempt to connect can block for some seconds, depending on the board. Vehicles that pass during this
  time are missed. The sketch therefore tries it only every 30 seconds.
- If the connection breaks after the server has executed the transaction, but before its answer arrives, this
  minute is counted twice.
- Use a different prefix for each camera, e.g. `traffic:north`.
