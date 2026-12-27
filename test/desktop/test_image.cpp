// Tests TinyTrafficCounter with pictures from memory, without a camera library.

#include <stdlib.h>
#include <string.h>

#include <vector>

#include "TestUtils.h"
#include "TinyTrafficCounter.h"

#ifdef TINY_CAMERA_DESKTOP
#error "TinyTrafficCounter.h must not depend on TinyCamera"
#endif

using namespace tiny_traffic;

static const size_t kWidth = 160;
static const size_t kHeight = 120;

/// Brightness of a road with a dark vehicle whose left edge is at `position`.
static int road(size_t x, size_t y, int position) {
  bool vehicle = (int)x >= position && (int)x < position + 40 && y >= 60 && y < 84;
  return vehicle ? 32 : 104 + (int)((x * 7 + y * 13) % 5);
}

/// Left edge in a frame: 35 frames of empty road, then it drives to the right.
static int positionOf(int frame) { return frame < 35 ? -1000 : (frame - 35) * 4 - 40; }

static const TrafficPixelFormat kFormats[] = {
    TrafficPixelFormat::Grayscale, TrafficPixelFormat::Rgb565,
    TrafficPixelFormat::Yuyv,      TrafficPixelFormat::Uyvy,
    TrafficPixelFormat::Rgb888,    TrafficPixelFormat::Rgba8888};

/// Writes a pixel; the bytes that must be ignored get a disturbing value.
static void put(uint8_t *p, TrafficPixelFormat format, int value, uint8_t other) {
  const int rgb565 = (value >> 3) << 11 | (value >> 2) << 5 | value >> 3;
  p[0] = (uint8_t)value;
  switch (format) {
    case TrafficPixelFormat::Rgb565:
      p[0] = (uint8_t)rgb565;
      p[1] = (uint8_t)(rgb565 >> 8);
      break;
    case TrafficPixelFormat::Yuyv:
      p[1] = other;
      break;
    case TrafficPixelFormat::Uyvy:
      p[0] = other;
      p[1] = (uint8_t)value;
      break;
    case TrafficPixelFormat::Rgba8888:
      p[3] = other;
      p[1] = p[2] = (uint8_t)value;
      break;
    case TrafficPixelFormat::Rgb888:
      p[1] = p[2] = (uint8_t)value;
      break;
    default:
      break;
  }
}

static void testFormats() {
  for (TrafficPixelFormat format : kFormats) {
    for (size_t padding : {0, 13}) {
      const size_t pixelBytes = bytesPerPixel(format);
      const size_t stride = kWidth * pixelBytes + padding;
      // The padding of the last row is missing: it must not be read.
      std::vector<uint8_t> data(stride * kHeight - padding);
      TinyTrafficCounter counter;
      CHECK(counter.begin());
      for (int frame = 0; frame < 100; frame++) {
        const uint8_t other = (uint8_t)(frame * 97);
        for (uint8_t &byte : data) byte = other;
        for (size_t y = 0; y < kHeight; y++) {
          for (size_t x = 0; x < kWidth; x++) {
            put(&data[y * stride + x * pixelBytes], format,
                road(x, y, positionOf(frame)), other);
          }
        }
        CHECK(counter.process(TrafficImage(data.data(), kWidth, kHeight, format,
                                           padding ? stride : 0, data.size())));
      }
      CHECK_EQ(counter.leftToRight(), 1);
      CHECK_EQ(counter.rightToLeft(), 0);
    }
  }
}

static void testBrightnessFunction() {
  // Any source, here a calculated picture. It must stay within the picture.
  TinyTrafficCounter counter;
  CHECK(counter.begin());
  bool inside = true;
  for (int frame = 0; frame < 100; frame++) {
    CHECK(counter.process(kWidth, kHeight, [&](size_t x, size_t y) {
      if (x >= kWidth || y >= kHeight) inside = false;
      return road(kWidth - 1 - x, y, positionOf(frame));  // mirrored
    }));
  }
  CHECK(inside);
  CHECK_EQ(counter.leftToRight(), 0);
  CHECK_EQ(counter.rightToLeft(), 1);
}

/// The vehicle that was cut out in the callback.
struct Vehicle {
  TinyTrafficCounter counter;
  TrafficImage picture;    // the picture that is being processed
  TrafficImage reference;  // if valid: cut the vehicle out of this one
  int margin = 0;
  int position = 0;  // left edge of the vehicle, in pixels
  // Results
  int count = 0;
  TrafficEvent event;
  int left = 0, top = 0, width = 0, height = 0;  // in pixels
  int countedAt = 0;                             // position at that moment
  std::vector<uint8_t> pixels;                   // copy without gaps
  std::vector<uint8_t> mask;
  int maskWidth = 0, maskHeight = 0;
};

static void cutOut(const TrafficEvent &event, void *context) {
  Vehicle &v = *static_cast<Vehicle *>(context);
  const TrafficImage &source = v.reference.isValid() ? v.reference : v.picture;
  const TrafficImage image = v.counter.vehicleImage(event, source, v.margin);
  const TrafficImage mask = v.counter.vehicleMask(event);
  CHECK(image.isValid());
  CHECK(mask.isValid());
  if (!image.isValid() || !mask.isValid()) return;
  CHECK(image.format == source.format);
  const size_t offset = (size_t)(image.data - source.data);
  v.count++;
  v.event = event;
  v.countedAt = v.position;
  v.top = (int)(offset / source.bytesPerRow());
  v.left = (int)(offset % source.bytesPerRow() / bytesPerPixel(source.format));
  v.width = (int)image.width;
  v.height = (int)image.height;
  CHECK(v.left + v.width <= (int)source.width);
  CHECK(v.top + v.height <= (int)source.height);
  v.pixels.clear();
  for (size_t y = 0; y < image.height; y++) {
    const uint8_t *row = image.pixel(0, y);
    v.pixels.insert(v.pixels.end(), row, row + image.rowBytes());
  }
  v.mask.clear();
  for (size_t y = 0; y < mask.height; y++) {
    const uint8_t *row = mask.pixel(0, y);
    v.mask.insert(v.mask.end(), row, row + mask.width);
  }
  v.maskWidth = (int)mask.width;
  v.maskHeight = (int)mask.height;
}

/// Drives the vehicle of road() through pictures of this format.
static void drive(Vehicle &v, TrafficPixelFormat format, size_t padding = 0) {
  const size_t pixelBytes = bytesPerPixel(format);
  const size_t stride = kWidth * pixelBytes + padding;
  std::vector<uint8_t> data(stride * kHeight);
  v.counter.setCallback(cutOut, &v);
  CHECK(v.counter.begin());
  for (int frame = 0; frame < 100; frame++) {
    v.position = positionOf(frame);
    for (size_t y = 0; y < kHeight; y++) {
      for (size_t x = 0; x < kWidth; x++) {
        put(&data[y * stride + x * pixelBytes], format, road(x, y, v.position), 0);
      }
    }
    v.picture = TrafficImage(data.data(), kWidth, kHeight, format, stride);
    CHECK(v.counter.process(v.picture));
  }
  CHECK_EQ(v.count, 1);
}

/// The result must be the vehicle (40x24 pixels at y = 60) with `border` pixels
/// around it; it may be off by one grid cell.
static void checkPosition(const Vehicle &v, int border) {
  CHECK(abs(v.left - (v.countedAt - border)) <= 2);
  CHECK(abs(v.left + v.width - (v.countedAt + 40 + border)) <= 2);
  CHECK(abs(v.top - (60 - border)) <= 2);
  CHECK(abs(v.top + v.height - (84 + border)) <= 2);
}

static void testVehicleImage() {
  for (TrafficPixelFormat format : kFormats) {
    for (size_t padding : {0, 16}) {
      Vehicle v;
      drive(v, format, padding);
      checkPosition(v, 0);
      // The pixels are those of the vehicle: compare the center.
      const size_t pixelBytes = bytesPerPixel(format);
      CHECK_EQ(v.pixels.size(), v.width * v.height * pixelBytes);
      uint8_t expected[4] = {};
      put(expected, format, 32, 0);
      const size_t center = (v.height / 2 * v.width + v.width / 2) * pixelBytes;
      if (center + pixelBytes > v.pixels.size()) continue;
      CHECK(memcmp(&v.pixels[center], expected, pixelBytes) == 0);
    }
  }
}

static void testVehicleImageMargin() {
  Vehicle v;
  v.margin = 3;  // cells of 2x2 pixels
  drive(v, TrafficPixelFormat::Grayscale);
  checkPosition(v, 6);
  // Limited to the picture.
  Vehicle large;
  large.margin = 1000;
  drive(large, TrafficPixelFormat::Rgb888);
  CHECK_EQ(large.left, 0);
  CHECK_EQ(large.top, 0);
  CHECK_EQ(large.width, kWidth);
  CHECK_EQ(large.height, kHeight);
}

static void testVehicleImageRegion() {
  // The grid covers only a part of the picture, but the margin may leave it.
  for (int margin : {0, 40}) {
    Vehicle v;
    v.margin = margin;
    TrafficConfig &config = v.counter.config();
    config.roiLeft = 10;
    config.roiRight = 95;
    config.roiTop = 40;
    config.roiBottom = 90;
    drive(v, TrafficPixelFormat::Grayscale);
    if (margin == 0) {
      checkPosition(v, 0);
    } else {
      CHECK(v.top < 48 && v.top + v.height > 108);
    }
  }
}

static void testVehicleImageOtherSize() {
  // The same view with four times the resolution, and with less than the grid.
  std::vector<uint8_t> data(640 * 480);
  Vehicle large;
  large.reference =
      TrafficImage(data.data(), 640, 480, TrafficPixelFormat::Grayscale);
  drive(large, TrafficPixelFormat::Grayscale);
  CHECK(abs(large.left - large.countedAt * 4) <= 8);
  CHECK(abs(large.width - 160) <= 16);
  CHECK(abs(large.top - 240) <= 8);
  CHECK(abs(large.height - 96) <= 16);
  Vehicle small;
  small.reference =
      TrafficImage(data.data(), 16, 12, TrafficPixelFormat::Grayscale);
  drive(small, TrafficPixelFormat::Grayscale);
  CHECK(small.width >= 4 && small.width <= 6);
  CHECK(small.height >= 2 && small.height <= 4);
}

static void testVehicleImageYuv() {
  // Must start at an even pixel and contain complete pairs.
  std::vector<uint8_t> data(99 * 75 * 2);
  TinyTrafficCounter counter;
  CHECK(counter.begin());
  for (TrafficPixelFormat format :
       {TrafficPixelFormat::Yuyv, TrafficPixelFormat::Uyvy}) {
    const TrafficImage image(data.data(), 99, 75, format);
    for (int left = 0; left < 80; left++) {
      for (int right = left; right < 80; right++) {
        TrafficEvent event;
        event.box.left = (int16_t)left;
        event.box.right = (int16_t)right;
        const TrafficImage part = counter.vehicleImage(event, image, 0);
        const size_t x = (size_t)(part.data - image.data) / 2;
        if (!part.isValid() || x % 2 != 0 || x + part.width > 99 ||
            (part.width % 2 != 0 && x + part.width != 99)) {
          CHECK(!"complete pairs");
        }
      }
    }
  }
}

static void testVehicleMask() {
  Vehicle v;
  drive(v, TrafficPixelFormat::Grayscale);
  // 40x24 pixels are 20x12 cells, and the vehicle has no holes.
  CHECK_EQ(v.maskWidth, v.event.box.width());
  CHECK_EQ(v.maskHeight, v.event.box.height());
  CHECK(abs(v.maskWidth - 20) <= 1);
  CHECK(abs(v.maskHeight - 12) <= 1);
  int cells = 0;
  for (uint8_t cell : v.mask) cells += cell != 0;
  CHECK(cells >= 19 * 11);
}

static void testVehicleInvalid() {
  std::vector<uint8_t> data(kWidth * kHeight);
  const TrafficImage image(data.data(), kWidth, kHeight,
                           TrafficPixelFormat::Grayscale);
  TinyTrafficCounter counter;
  TrafficEvent event;
  CHECK(!counter.vehicleImage(event, image).isValid());  // not started
  CHECK(!counter.vehicleMask(event).isValid());
  CHECK(counter.begin());
  CHECK(counter.vehicleImage(event, image).isValid());
  CHECK(counter.vehicleMask(event).isValid());
  CHECK(!counter.vehicleImage(event, TrafficImage()).isValid());
  CHECK(!counter.vehicleImage(event, image, -5).isValid());  // nothing is left
  // Not in the grid, e.g. an event from before the settings were changed.
  event.box.left = event.box.right = 80;
  CHECK(!counter.vehicleMask(event).isValid());
  CHECK(!counter.vehicleImage(event, image, 0).isValid());
  counter.end();
  event.box = TrafficBox();
  CHECK(!counter.vehicleImage(event, image).isValid());
  CHECK(!counter.vehicleMask(event).isValid());
}

static void testErrors() {
  std::vector<uint8_t> data(kWidth * kHeight * 2);
  const TrafficPixelFormat gray = TrafficPixelFormat::Grayscale;
  TinyTrafficCounter counter;
  CHECK(counter.error() == TrafficError::None);
  CHECK(!counter.process(TrafficImage(data.data(), kWidth, kHeight, gray)));
  CHECK(counter.error() == TrafficError::NotStarted);
  CHECK(!counter.process(1, 1, [](size_t, size_t) { return 0; }));
  CHECK(counter.error() == TrafficError::NotStarted);

  CHECK(counter.begin());
  CHECK(counter.error() == TrafficError::None);
  const TrafficImage invalid[] = {
      TrafficImage(),
      TrafficImage(nullptr, kWidth, kHeight, gray),
      TrafficImage(data.data(), 0, kHeight, gray),
      TrafficImage(data.data(), kWidth, 0, gray),
      TrafficImage(data.data(), kWidth, kHeight, gray, kWidth - 1),
      TrafficImage(data.data(), kWidth, kHeight, gray, 0, kWidth * kHeight - 1),
      TrafficImage(data.data(), kWidth, kHeight, TrafficPixelFormat::Rgb888, 0,
                   data.size()),
  };
  for (const TrafficImage &image : invalid) {
    CHECK(!counter.process(image));
    CHECK(counter.error() == TrafficError::InvalidImage);
  }
  CHECK(!counter.process(0, 1, [](size_t, size_t) { return 0; }));
  CHECK(counter.error() == TrafficError::InvalidImage);
  CHECK(counter.process(TrafficImage(data.data(), kWidth, kHeight, gray)));
  CHECK(counter.error() == TrafficError::None);

  counter.config().linePosition = 0;
  CHECK(!counter.begin());
  CHECK(counter.error() == TrafficError::InvalidConfig);
  TrafficConfig config;
  config.roiLeft = 100;
  CHECK(!TinyTrafficCounter(config).begin());
  config.roiLeft = 0;
  config.allocate = [](size_t) -> void * { return nullptr; };
  TinyTrafficCounter noMemory(config);
  CHECK(!noMemory.begin());
  CHECK(noMemory.error() == TrafficError::OutOfMemory);
}

static const Test tests[] = {
    {"Formats", testFormats},
    {"BrightnessFunction", testBrightnessFunction},
    {"VehicleImage", testVehicleImage},
    {"VehicleImageMargin", testVehicleImageMargin},
    {"VehicleImageRegion", testVehicleImageRegion},
    {"VehicleImageOtherSize", testVehicleImageOtherSize},
    {"VehicleImageYuv", testVehicleImageYuv},
    {"VehicleMask", testVehicleMask},
    {"VehicleInvalid", testVehicleInvalid},
    {"Errors", testErrors},
};

int main(int argc, char **argv) { return runTests(tests, argc, argv); }
