// Counts the vehicles and adds them to statistics in a Redis database: per
// minute, hour, day, month, weekday of each week, for a typical week and in total.
// The levels are defined in TrafficStatistics.h. The time comes from an NTP server.
//
// The server can be the official one or another microcontroller with TinyREDIS.
// Show the result with the web page in the Dashboard folder, or e.g. with:
// redis-cli hgetall traffic:hours:2026-12-28
//
// Dependencies: install these libraries in addition to TinyTrafficCounter
// - TinyCamera: https://github.com/pschatzmann/TinyCamera (the pictures)
// - TinyREDIS:  https://github.com/pschatzmann/TinyREDIS (the database client)
// - TinyNTP:    https://github.com/pschatzmann/TinyNTP (time and time zone)
// WiFi.h and WiFiUdp.h are part of the board package. You also need a Redis
// server in your network, and access to an NTP server (by default the internet).
//
// See the TrafficCounter example for how to place the camera.

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <TinyCamera.h>
#include <TinyCameraPins.h>
#include <TinyTrafficCounter.h>
#include <RedisClient.h>
#include <TinyNTP.h>
#include "TrafficStatistics.h"

const char *ssid = "YOUR_SSID";
const char *password = "YOUR_PASSWORD";
#ifndef REDIS_HOST
#define REDIS_HOST "192.168.1.44"
#endif
// The statistics use the local time: select your zone, see TinyTimeZones.h of
// TinyNTP.
const char *timeZone = TZ_EUROPE_ZURICH;

const uint32_t kSendInterval = 5000;    // ms
const uint32_t kRetryInterval = 30000;  // ms, if the server is not available
const uint32_t kMaxDelay = 60000;       // ms, if the road is never empty
const uint32_t kTimeInterval = 3600000;  // ms, to correct the clock

TinyCamera camera;
TinyTrafficCounter counter;
WiFiClient wifi;
RedisClient redis(wifi);
TrafficStatistics statistics(redis, "traffic", timeZone);
TinyNTPClient<WiFiUDP> ntp(NTP_HOST_POOL, 123, 1000);

uint32_t lastSend = 0;
uint32_t sendInterval = kSendInterval;
uint32_t lastTimeUpdate = 0;

void onVehicle(const TrafficEvent &event, void *) {
  Serial.println(toString(event.direction));
  statistics.add(event.direction, ntp.getTimeSec());  // is sent later
}

/// Captures and analyses one frame.
bool update() {
  TinyCameraFrame frame = camera.captureFrame();
  if (!frame) return false;
  TrafficImage image(frame.data(), frame.width(), frame.height(),
                     TrafficPixelFormat::Rgb565, 0, frame.size());
  return counter.process(image);
}

void sendStatistics() {
  const uint32_t waiting = millis() - lastSend;
  if (statistics.pending() == 0 || waiting < sendInterval) return;
  // No pictures are analysed while we are sending, so wait for an empty road.
  if (counter.tracker().trackCount() > 0 && waiting < kMaxDelay) return;
  // Usually one minute is waiting, and more after the server was not available.
  bool ok = true;
  for (int i = 0; i < 10 && ok && statistics.pending() > 0; i++) {
    ok = statistics.send();
  }
  if (!ok) Serial.println(redis.lastError());
  sendInterval = ok ? kSendInterval : kRetryInterval;
  lastSend = millis();
}

void updateTime() {
  if (millis() - lastTimeUpdate < kTimeInterval) return;
  if (counter.tracker().trackCount() > 0) return;
  ntp.update();  // if it fails, the clock just continues
  lastTimeUpdate = millis();
}

void setup() {
  Serial.begin(115200);
  TinyCameraLogger.begin(TinyCameraLogLevel::Warn);

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  // redis.setPassword("secret");
  if (!redis.begin(REDIS_HOST)) {
    Serial.println(redis.lastError());  // tries again when there is data
  }
  // Without the time we do not know where to add the vehicles.
  while (!ntp.begin()) {
    Serial.println("No answer from the NTP server");
    delay(5000);
  }
  lastTimeUpdate = millis();

  camera_config_t config = TinyCamera::defaultConfig();
  config.pixel_format = PIXFORMAT_RGB565;  // must be uncompressed
  config.frame_size = FRAMESIZE_QQVGA;     // 160x120 is enough
  // Replace this with the preset of your board (see TinyCameraPins.h) or set
  // the config.pin_... fields.
  setPinsAiThinker(config);

  counter.setCallback(onVehicle);
  if (!camera.begin(config)) {
    Serial.println("Camera problem");
    while (true) delay(1000);
  }
  if (!counter.begin()) {
    Serial.println(toString(counter.error()));
    while (true) delay(1000);
  }
  Serial.println("Counting...");
}

void loop() {
  if (!update()) delay(100);
  sendStatistics();
  updateTime();
}
