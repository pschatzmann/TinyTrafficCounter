#pragma once
/**
 * TinyTrafficCounter - counts the vehicles that drive through a sequence of
 * pictures, separately for left to right and right to left. The pictures can
 * come from any source, e.g. TinyCamera: the library does not depend on a camera
 * library or on Arduino.
 *
 * How it works: each picture is reduced to a small grayscale grid. Cells that
 * differ from the learned background are grouped into blobs, the blobs are
 * tracked, and a vehicle is counted when its center crosses a vertical line.
 */

#include <math.h>
#include <stdlib.h>

#include "TinyTrafficCounter/MotionDetector.h"
#include "TinyTrafficCounter/TrafficImage.h"
#include "TinyTrafficCounter/TrafficTypes.h"
#include "TinyTrafficCounter/VehicleTracker.h"

namespace tiny_traffic {

/**
 * Counts vehicles by direction in the pictures provided by the caller.
 *
 * Usage:
 *   TinyTrafficCounter counter;
 *   counter.begin();
 *   ...
 *   // for each picture
 *   counter.process(TrafficImage(data, 160, 120, TrafficPixelFormat::Rgb565));
 *   counter.leftToRight(); counter.rightToLeft();
 */
class TinyTrafficCounter {
 public:
  /// Called for every counted vehicle; `context` is the value given to
  /// setCallback().
  using Callback = void (*)(const TrafficEvent &event, void *context);

  TinyTrafficCounter() = default;
  explicit TinyTrafficCounter(const TrafficConfig &config) : config_(config) {}

  /// Settings; changes take effect with the next begin().
  TrafficConfig &config() { return config_; }

  /// Allocates the memory and starts learning the empty road. If it returns
  /// false, see error().
  bool begin() {
    if (!config_.isValid()) return fail(TrafficError::InvalidConfig);
    if (!motion_.begin(config_)) return fail(TrafficError::OutOfMemory);
    tracker_.begin(config_);
    frames_ = 0;
    bigEndian_ = config_.rgb565Order == Rgb565Order::BigEndian;
    roughnessBig_ = roughnessLittle_ = 0;
    error_ = TrafficError::None;
    reset();
    return true;
  }

  /// Releases the memory. The counts are kept.
  void end() {
    motion_.end();
    tracker_.clear();
  }

  /**
   * Analyses a picture in memory. The pictures may have any size, but should
   * all have the same. If it returns false, see error().
   */
  bool process(const TrafficImage &image) {
    if (!motion_) return fail(TrafficError::NotStarted);
    if (!image.isValid()) return fail(TrafficError::InvalidImage);
    switch (image.format) {
      case TrafficPixelFormat::Rgb565:
        updateByteOrder(image);
        if (bigEndian_) return processPixels(image, rgb565Big);
        return processPixels(image, rgb565Little);
      case TrafficPixelFormat::Uyvy:
        return processPixels(image, secondByte);
      case TrafficPixelFormat::Rgb888:
      case TrafficPixelFormat::Rgba8888:
        return processPixels(image, rgb888);
      default:  // Grayscale, Yuyv
        return processPixels(image, firstByte);
    }
  }

  /**
   * Analyses a picture that is not available as TrafficImage, e.g. in another
   * format. `brightness(size_t x, size_t y)` must return the brightness (0-255)
   * of a pixel. It is called for up to 16 pixels per cell of the analysis grid.
   */
  template <typename Brightness>
  bool process(size_t width, size_t height, Brightness brightness) {
    if (!motion_) return fail(TrafficError::NotStarted);
    if (width == 0 || height == 0) return fail(TrafficError::InvalidImage);
    fillGrid(width, height, brightness);
    analyse();
    error_ = TrafficError::None;
    return true;
  }

  /// Why the last begin() or process() returned false.
  TrafficError error() const { return error_; }

  /// Vehicles that crossed the line from left to right.
  uint32_t leftToRight() const { return leftToRight_; }
  /// Vehicles that crossed the line from right to left.
  uint32_t rightToLeft() const { return rightToLeft_; }
  /// All vehicles.
  uint32_t total() const { return leftToRight_ + rightToLeft_; }

  /// Sets the counts to zero.
  void reset() { leftToRight_ = rightToLeft_ = 0; }

  /// Learns the empty road again, e.g. after the camera was moved. The counts
  /// are kept.
  void relearn() {
    motion_.relearn();
    tracker_.clear();
  }

  /// True while the empty road is being learned; nothing is counted then.
  bool isLearning() const { return motion_.isLearning(); }

  /// True while the lights of the vehicles are counted, see NightMode.
  bool isNight() const { return motion_.isNight(); }

  /// Registers a function that is called for every counted vehicle.
  void setCallback(Callback callback, void *context = nullptr) {
    callback_ = callback;
    context_ = context;
  }

  /// The detected movements of the last frame, for diagnostics.
  const MotionDetector &motion() const { return motion_; }
  /// The vehicles that are currently followed, for diagnostics.
  const VehicleTracker &tracker() const { return tracker_; }

 private:
  TrafficConfig config_;
  MotionDetector motion_;
  VehicleTracker tracker_;
  Callback callback_ = nullptr;
  void *context_ = nullptr;
  TrafficError error_ = TrafficError::None;
  bool bigEndian_ = false;
  uint64_t roughnessBig_ = 0;
  uint64_t roughnessLittle_ = 0;
  uint32_t frames_ = 0;
  uint32_t leftToRight_ = 0;
  uint32_t rightToLeft_ = 0;

  bool fail(TrafficError error) {
    error_ = error;
    return false;
  }

  /// `convert` returns the brightness of the pixel at an address.
  template <typename Convert>
  bool processPixels(const TrafficImage &image, Convert convert) {
    return process(image.width, image.height, [&](size_t x, size_t y) {
      return convert(image.pixel(x, y));
    });
  }

  /// Finds, tracks and counts the vehicles in the grid.
  void analyse() {
    frames_++;
    if (!motion_.detect()) {
      tracker_.clear();
      return;
    }
    tracker_.setNight(motion_.isNight());
    tracker_.update(motion_.blobCount() > 0 ? &motion_.blob(0) : nullptr,
                    motion_.blobCount(),
                    [this](const TrafficTrack &track, TrafficDirection dir) {
                      onCounted(track, dir);
                    });
  }

  void onCounted(const TrafficTrack &track, TrafficDirection direction) {
    if (direction == TrafficDirection::LeftToRight) {
      leftToRight_++;
    } else {
      rightToLeft_++;
    }
    if (callback_ == nullptr) return;
    TrafficEvent event;
    event.direction = direction;
    event.trackId = track.id;
    event.frame = frames_;
    event.box = track.box;
    event.speed = fabsf(track.vx) * 100 / config_.gridWidth;
    event.night = motion_.isNight();
    callback_(event, context_);
  }

  /**
   * Camera drivers differ in the byte order of RGB565. With the wrong order a
   * picture looks like noise, so the right one is the order that gives the
   * smaller differences between neighbouring pixels. This is measured while the
   * background is being learned.
   */
  void updateByteOrder(const TrafficImage &image) {
    if (config_.rgb565Order != Rgb565Order::Auto || !motion_.isLearning()) {
      return;
    }
    const size_t rowStep = image.height > 60 ? image.height / 60 : 1;
    for (size_t y = 0; y < image.height; y += rowStep) {
      const uint8_t *p = image.pixel(0, y);
      for (size_t x = 1; x < image.width; x++, p += 2) {
        roughnessBig_ += (uint64_t)abs(rgb565Big(p) - rgb565Big(p + 2));
        roughnessLittle_ +=
            (uint64_t)abs(rgb565Little(p) - rgb565Little(p + 2));
      }
    }
    const bool big = roughnessBig_ < roughnessLittle_;
    if (big != bigEndian_) {
      bigEndian_ = big;
      relearn();  // what was learned so far is wrong
    }
  }

  // Brightness of the pixel at an address. Red and blue have the same weight,
  // so that it does not matter whether the data is RGB or BGR.
  static int firstByte(const uint8_t *p) { return p[0]; }
  static int secondByte(const uint8_t *p) { return p[1]; }
  static int rgb888(const uint8_t *p) { return (p[0] + 2 * p[1] + p[2]) >> 2; }
  static int rgb565Big(const uint8_t *p) {
    return brightness565((p[0] << 8) | p[1]);
  }
  static int rgb565Little(const uint8_t *p) {
    return brightness565((p[1] << 8) | p[0]);
  }
  static int brightness565(int pixel) {
    int red = (pixel >> 8) & 0xF8;
    int green = (pixel >> 3) & 0xFC;
    int blue = (pixel << 3) & 0xF8;
    return (red + 2 * green + blue) >> 2;
  }

  /// Reduces the region of interest to the analysis grid. Each cell is the
  /// average of up to 4x4 pixels spread over its area.
  template <typename Brightness>
  void fillGrid(size_t width, size_t height, Brightness &brightness) {
    const size_t columns = config_.gridWidth;
    const size_t rows = config_.gridHeight;
    const size_t left = width * config_.roiLeft / 100;
    const size_t top = height * config_.roiTop / 100;
    const size_t roiWidth = atLeastOne(width * config_.roiRight / 100 - left);
    const size_t roiHeight = atLeastOne(height * config_.roiBottom / 100 - top);
    const size_t samplesX = samplesPerCell(roiWidth, columns);
    const size_t samplesY = samplesPerCell(roiHeight, rows);
    const uint16_t samples = (uint16_t)(samplesX * samplesY);
    uint8_t *grid = motion_.input();
    for (size_t row = 0; row < rows; row++) {
      for (size_t column = 0; column < columns; column++) {
        int sum = 0;
        for (size_t sy = 0; sy < samplesY; sy++) {
          size_t y = top + (row * samplesY + sy) * roiHeight / (rows * samplesY);
          for (size_t sx = 0; sx < samplesX; sx++) {
            size_t x = left + (column * samplesX + sx) * roiWidth /
                                  (columns * samplesX);
            sum += brightness(x, y);
          }
        }
        *grid++ = (uint8_t)(sum / samples);
      }
    }
  }

  static size_t atLeastOne(size_t value) { return value > 0 ? value : 1; }

  static size_t samplesPerCell(size_t pixels, size_t cells) {
    size_t result = pixels / cells;
    return result < 1 ? 1 : (result > 4 ? 4 : result);
  }
};

}  // namespace tiny_traffic

#ifdef ARDUINO
using namespace tiny_traffic;  // for Arduino sketches, as in TinyCamera
#endif
