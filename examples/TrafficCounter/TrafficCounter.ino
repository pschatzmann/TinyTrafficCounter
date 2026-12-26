// Counts the vehicles that drive through the picture and prints every vehicle
// and the totals to Serial.
//
// Place the camera at the side of the road, so that the vehicles cross the
// picture horizontally, and fix it well. Use the TrafficSetup example to check
// the picture. The camera must be active for about 30 frames before the first
// vehicle is counted: it learns how the empty road looks.

#include <Arduino.h>
#include <TinyCamera.h>
#include <TinyCameraPins.h>
#include <TinyTrafficCounter.h>

using namespace tiny_camera;
using namespace tiny_traffic;

TinyCamera camera;
TinyTrafficCounter counter;

void onVehicle(const TrafficEvent &event, void *) {
  Serial.print(toString(event.direction));
  Serial.print(" - total left to right: ");
  Serial.print(counter.leftToRight());
  Serial.print(", right to left: ");
  Serial.println(counter.rightToLeft());
}

/// Captures and analyses one frame.
bool update() {
  TinyCameraFrame frame = camera.captureFrame();
  if (!frame) return false;
  // The size is optional: it is used to reject incomplete frames.
  TrafficImage image(frame.data(), frame.width(), frame.height(),
                     TrafficPixelFormat::Rgb565, 0, frame.size());
  return counter.process(image);
}

void setup() {
  Serial.begin(115200);
  TinyCameraLogger.begin(TinyCameraLogLevel::Warn);

  // Optional: adapt the settings to the scene, e.g.
  // counter.config().roiTop = 30;           // ignore the sky
  // counter.config().minVehicleWidth = 15;  // ignore pedestrians
  // counter.config().allocate = ps_malloc;  // PSRAM, on the Pico: pmalloc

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
}
