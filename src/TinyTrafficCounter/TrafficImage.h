#pragma once
/**
 * Description of a picture in memory: the input of TinyTrafficCounter.
 */

#include <stddef.h>
#include <stdint.h>

namespace tiny_traffic {

/// How the pixels are stored. RGB and BGR are treated alike.
enum class TrafficPixelFormat : uint8_t {
  Grayscale,  // 1 byte
  Rgb565,     // 2 bytes, byte order: see TrafficConfig::rgb565Order
  Yuyv,       // 2 bytes, brightness first (YUV 4:2:2)
  Uyvy,       // 2 bytes, brightness second (YUV 4:2:2)
  Rgb888,     // 3 bytes
  Rgba8888,   // 4 bytes, the last one is ignored
};

/// Size of a pixel in bytes.
inline size_t bytesPerPixel(TrafficPixelFormat format) {
  switch (format) {
    case TrafficPixelFormat::Grayscale:
      return 1;
    case TrafficPixelFormat::Rgb888:
      return 3;
    case TrafficPixelFormat::Rgba8888:
      return 4;
    default:
      return 2;
  }
}

/// A picture in memory. The data is not copied and must only be valid during
/// the call of TinyTrafficCounter::process().
struct TrafficImage {
  const uint8_t *data = nullptr;
  size_t width = 0;
  size_t height = 0;
  TrafficPixelFormat format = TrafficPixelFormat::Grayscale;
  /// Bytes from one row to the next; 0: there is no gap between the rows.
  size_t stride = 0;
  /// Number of available bytes, to detect incomplete pictures; 0: not checked.
  size_t size = 0;

  TrafficImage() = default;
  TrafficImage(const uint8_t *data, size_t width, size_t height,
               TrafficPixelFormat format, size_t stride = 0, size_t size = 0)
      : data(data),
        width(width),
        height(height),
        format(format),
        stride(stride),
        size(size) {}

  size_t rowBytes() const { return width * bytesPerPixel(format); }
  size_t bytesPerRow() const { return stride != 0 ? stride : rowBytes(); }

  bool isValid() const {
    return data != nullptr && width > 0 && height > 0 &&
           bytesPerRow() >= rowBytes() &&
           (size == 0 || size >= bytesPerRow() * (height - 1) + rowBytes());
  }

  const uint8_t *pixel(size_t x, size_t y) const {
    return data + y * bytesPerRow() + x * bytesPerPixel(format);
  }
};

}  // namespace tiny_traffic
