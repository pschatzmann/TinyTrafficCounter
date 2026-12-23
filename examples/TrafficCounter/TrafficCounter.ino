// Counts the vehicles that drive through the picture and prints every vehicle
// and the totals to Serial.
//
// Place the camera at the side of the road, so that the vehicles cross the
// picture horizontally, and fix it well. Use the TrafficSetup example to check
// the picture. The camera must be active for about 30 frames before the first
// vehicle is counted: it learns how the empty road looks.

#include <Arduino.h>
#include <TinyCameraPins.h>
#include <TinyTrafficCounter.h>

using namespace tiny_camera;
using namespace tiny_traffic;

TinyTrafficCounter counter;

void onVehicle(const TrafficEvent &event, void *) {
  Serial.print(toString(event.direction));
  Serial.print(" - total left to right: ");
  Serial.print(counter.leftToRight());
  Serial.print(", right to left: ");
  Serial.println(counter.rightToLeft());
}

void setup() {
  Serial.begin(115200);
  TinyCameraLogger.begin(TinyCameraLogLevel::Warn);

  // Optional: adapt the settings to the scene, e.g.
  // counter.config().roiTop = 30;           // ignore the sky
  // counter.config().minVehicleWidth = 15;  // ignore pedestrians
  // counter.config().allocate = ps_malloc;  // PSRAM, on the Pico: pmalloc

  camera_config_t camera = TinyTrafficCounter::defaultCameraConfig();
  // Replace this with the preset of your board (see TinyCameraPins.h) or set
  // the camera.pin_... fields.
  setPinsAiThinker(camera);

  counter.setCallback(onVehicle);
  if (!counter.begin(camera)) {
    Serial.println("Camera or memory problem");
    while (true) delay(1000);
  }
  Serial.println("Counting...");
}

void loop() {
  if (!counter.update()) delay(100);
}
