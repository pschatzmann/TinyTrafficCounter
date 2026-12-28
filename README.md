# TinyTrafficCounter

[![Arduino Library](https://img.shields.io/badge/Arduino-Library-blue.svg)](https://www.arduino.cc/reference/en/libraries/)
[![CMake](https://img.shields.io/badge/CMake-Supported-blue.svg)](docs/Desktop.md)
[![Header Only](https://img.shields.io/badge/Header-Only-blue.svg)](src/TinyTrafficCounter.h)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-green.svg)](License.txt)

A header-only C++ library that counts the vehicles driving through the picture of a camera,
separately for **left to right** and **right to left**, by day and by night. The pictures can come from
any source. Together with [TinyCamera](https://github.com/pschatzmann/TinyCamera), the same sketch is meant
for ESP32, RP2040, STM32 and the desktop.

It uses motion detection and tracking, not a neural network. It therefore needs no model and little
memory, but it counts everything that is large enough and crosses the picture.

```C++
#include <Arduino.h>
#include <TinyCamera.h>
#include <TinyCameraPins.h>
#include <TinyTrafficCounter.h>

TinyCamera camera;
TinyTrafficCounter counter;

void setup() {
  Serial.begin(115200);
  camera_config_t config = TinyCamera::defaultConfig();
  config.pixel_format = PIXFORMAT_RGB565;  // must be uncompressed
  config.frame_size = FRAMESIZE_QQVGA;     // 160x120 is enough
  setPinsAiThinker(config);                // the preset for your board
  if (!camera.begin(config)) Serial.println("Camera problem");
  if (!counter.begin()) Serial.println(toString(counter.error()));
}

void loop() {
  TinyCameraFrame frame = camera.captureFrame();
  if (!frame) return;
  counter.process(TrafficImage(frame.data(), frame.width(), frame.height(),
                               TrafficPixelFormat::Rgb565, 0, frame.size()));
  // counter.leftToRight(), counter.rightToLeft(), counter.total()
}
```

## Documentation

- [How it works](docs/HowItWorks.md): the algorithm and its memory needs
- [Usage](docs/Usage.md): the API, events, pictures of the vehicles and the example sketches
- [Image sources](docs/ImageSources.md): pictures from TinyCamera or any other source
- [Camera setup](docs/CameraSetup.md): placing the camera, multiple vehicles and limitations
- [Statistics](docs/Statistics.md): summaries per minute, hour, day, month and weekday in a Redis database, and a dashboard with charts
- [Configuration](docs/Configuration.md): all settings
- [Day and night](docs/DayAndNight.md): adapting to the light, and the night mode
- [Desktop build and tests](docs/Desktop.md): CMake, tests and running the sketches on a PC

## Installation in Arduino

You can download the library as zip and call include Library -> zip library. Or you can git clone this project into the Arduino libraries folder e.g. with

```
cd  ~/Documents/Arduino/libraries
git clone https://github.com/pschatzmann/TinyTrafficCounter.git
```

I recommend to use git because you can easily update to the latest version just by executing the ```git pull``` command in the project folder.

### Optional dependencies

The library itself has no dependencies. The examples that use a camera need [TinyCamera](https://github.com/pschatzmann/TinyCamera): install it the same way. The TrafficRedis example also needs [TinyREDIS](https://github.com/pschatzmann/TinyREDIS) and [TinyNTP](https://github.com/pschatzmann/TinyNTP).

## Status

The library is tested on the desktop with simulated traffic. The sketches compile for ESP32, ESP32-S3, ESP32-P4, RP2040 and STM32H7, but have not been tested with a real camera on a road yet.
