// Counts vehicles in pictures that do not come from TinyCamera: this sketch
// draws a road with a vehicle into a buffer. Replace drawPicture() with your
// own source, e.g. another camera library, a file or a network stream.

#include <Arduino.h>
#include <TinyTrafficCounter.h>

using namespace tiny_traffic;

const int kWidth = 160;
const int kHeight = 120;

TinyTrafficCounter counter;
uint8_t picture[kWidth * kHeight];  // one byte per pixel
int position = -40;                 // left edge of the vehicle
int step = 4;

void drawPicture() {
  memset(picture, 110, sizeof(picture));
  for (int y = 60; y < 84; y++) {
    for (int x = position; x < position + 40; x++) {
      if (x >= 0 && x < kWidth) picture[y * kWidth + x] = 30;
    }
  }
  // Only the road is visible while the counter is learning.
  if (counter.isLearning()) return;
  position += step;
  if (position > kWidth || position < -40) step = -step;
}

void onVehicle(const TrafficEvent &event, void *) {
  Serial.print(toString(event.direction));
  Serial.print(" - total left to right: ");
  Serial.print(counter.leftToRight());
  Serial.print(", right to left: ");
  Serial.println(counter.rightToLeft());
}

void setup() {
  Serial.begin(115200);
  counter.setCallback(onVehicle);
  if (!counter.begin()) {
    Serial.println(toString(counter.error()));
    while (true) delay(1000);
  }
}

void loop() {
  drawPicture();
  TrafficImage image(picture, kWidth, kHeight, TrafficPixelFormat::Grayscale);
  if (!counter.process(image)) Serial.println(toString(counter.error()));
  delay(30);
}
