// Cuts out every counted vehicle: prints the size of its picture and its shape
// to Serial. Fill in usePicture() to store, send or display the picture.
//
// See the TrafficCounter example for how to place the camera. At night only the
// lights of the vehicles are found, so the shape is that of a light.

#include <Arduino.h>
#include <TinyCamera.h>
#include <TinyCameraPins.h>
#include <TinyTrafficCounter.h>

TinyCamera camera;
TinyTrafficCounter counter;

/// The picture is a part of the camera frame: it is only valid during this call,
/// and there is a gap between its rows.
void usePicture(const TrafficImage &vehicle) {
  size_t bytes = 0;
  for (size_t y = 0; y < vehicle.height; y++) {
    const uint8_t *row = vehicle.pixel(0, y);
    // e.g. file.write(row, vehicle.rowBytes());
    (void)row;
    bytes += vehicle.rowBytes();
  }
  Serial.print("Picture: ");
  Serial.print((unsigned)vehicle.width);
  Serial.print("x");
  Serial.print((unsigned)vehicle.height);
  Serial.print(" pixels, ");
  Serial.print((unsigned)bytes);
  Serial.println(" bytes");
}

void printShape(const TrafficImage &mask) {
  for (size_t y = 0; y < mask.height; y++) {
    for (size_t x = 0; x < mask.width; x++) {
      Serial.print(*mask.pixel(x, y) != 0 ? '#' : '.');
    }
    Serial.println();
  }
}

/// Called during process(); `context` is the picture that is being processed.
void onVehicle(const TrafficEvent &event, void *context) {
  const TrafficImage &image = *static_cast<const TrafficImage *>(context);
  Serial.println(toString(event.direction));
  usePicture(counter.vehicleImage(event, image));
  printShape(counter.vehicleMask(event));
}

/// Captures and analyses one frame.
bool update() {
  TinyCameraFrame frame = camera.captureFrame();
  if (!frame) return false;
  TrafficImage image(frame.data(), frame.width(), frame.height(),
                     TrafficPixelFormat::Rgb565, 0, frame.size());
  counter.setCallback(onVehicle, &image);
  return counter.process(image);
}

void setup() {
  Serial.begin(115200);
  TinyCameraLogger.begin(TinyCameraLogLevel::Warn);

  camera_config_t config = TinyCamera::defaultConfig();
  config.pixel_format = PIXFORMAT_RGB565;  // must be uncompressed
  config.frame_size = FRAMESIZE_QVGA;      // 320x240, for more details
  // Replace this with the preset of your board (see TinyCameraPins.h) or set
  // the config.pin_... fields.
  setPinsAiThinker(config);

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
