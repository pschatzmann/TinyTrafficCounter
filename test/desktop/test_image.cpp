// Tests TinyTrafficCounter with pictures from memory, without a camera library.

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
    {"Errors", testErrors},
};

int main(int argc, char **argv) { return runTests(tests, argc, argv); }
