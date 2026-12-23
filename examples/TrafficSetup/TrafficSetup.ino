// Helps to align the camera and to find the right settings: prints once per
// second what the counter sees as text, together with the frame rate.
//
//   #  moving     .:-=+*  brightness of the picture     |  counting line

#include <Arduino.h>
#include <TinyCameraPins.h>
#include <TinyTrafficCounter.h>

using namespace tiny_camera;
using namespace tiny_traffic;

TinyTrafficCounter counter;
uint32_t frames = 0;
uint32_t lastPrint = 0;

void printPicture() {
  const MotionDetector &motion = counter.motion();
  const char shades[] = " .:-=+*";
  const int line = motion.width() * counter.config().linePosition / 100;
  char text[161];
  // Characters are about twice as high as wide: print every second row.
  for (int y = 0; y < motion.height(); y += 2) {
    int length = 0;
    for (int x = 0; x < motion.width() && length < 160; x++) {
      char c = shades[motion.gray(x, y) * 7 / 256];
      if (x == line) c = '|';
      if (motion.isMoving(x, y)) c = '#';
      text[length++] = c;
    }
    text[length] = 0;
    Serial.println(text);
  }
}

void setup() {
  Serial.begin(115200);
  TinyCameraLogger.begin(TinyCameraLogLevel::Warn);

  camera_config_t camera = TinyTrafficCounter::defaultCameraConfig();
  // Replace this with the preset of your board (see TinyCameraPins.h) or set
  // the camera.pin_... fields.
  setPinsAiThinker(camera);

  if (!counter.begin(camera)) {
    Serial.println("Camera or memory problem");
    while (true) delay(1000);
  }
  lastPrint = millis();
}

void loop() {
  if (counter.update()) frames++;

  uint32_t elapsed = millis() - lastPrint;
  if (elapsed < 1000) return;
  printPicture();
  Serial.print(counter.isLearning() ? "learning, " : "ready, ");
  Serial.print(frames * 1000.0f / elapsed);
  Serial.print(" frames/s, vehicles in the picture: ");
  Serial.print(counter.tracker().trackCount());
  Serial.print(", left to right: ");
  Serial.print(counter.leftToRight());
  Serial.print(", right to left: ");
  Serial.println(counter.rightToLeft());
  frames = 0;
  lastPrint = millis();
}
