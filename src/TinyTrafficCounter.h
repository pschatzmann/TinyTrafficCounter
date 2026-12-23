#pragma once
/**
 * TinyTrafficCounter - a header-only C++ library that counts the vehicles that
 * drive through the picture of a camera, separately for left to right and right
 * to left. Frames come from TinyCamera
 * (https://github.com/pschatzmann/TinyCamera), so it runs on ESP32, RP2040,
 * STM32 and on the desktop.
 *
 * How it works: each frame is reduced to a small grayscale grid. Cells that
 * differ from the learned background are grouped into blobs, the blobs are
 * tracked, and a vehicle is counted when its center crosses a vertical line.
 */

#include <TinyCamera.h>
#include <math.h>
#include <stdlib.h>

#include "TinyTrafficCounter/MotionDetector.h"
#include "TinyTrafficCounter/TrafficTypes.h"
#include "TinyTrafficCounter/VehicleTracker.h"

namespace tiny_traffic {

/**
 * Counts vehicles by direction.
 *
 * Usage:
 *   TinyTrafficCounter counter;
 *   camera_config_t camera = TinyTrafficCounter::defaultCameraConfig();
 *   setPinsAiThinker(camera);  // from TinyCameraPins.h
 *   counter.begin(camera);
 *   ...
 *   counter.update();  // in loop()
 *   counter.leftToRight(); counter.rightToLeft();
 *
 * To use a camera that you manage yourself, call begin() without parameters
 * and pass each frame to process().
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

  /**
   * TinyCamera's defaults with RGB565, which all platforms support, and a small
   * frame size (160x120), which is all the analysis needs. The pins must still
   * be set.
   */
  static camera_config_t defaultCameraConfig() {
    camera_config_t camera = tiny_camera::TinyCamera::defaultConfig();
    camera.pixel_format = PIXFORMAT_RGB565;
    camera.frame_size = FRAMESIZE_QQVGA;
    return camera;
  }

  /// Starts the camera and the analysis.
  bool begin(const camera_config_t &camera) {
    if (camera.pixel_format == PIXFORMAT_JPEG) {
      tiny_camera::TinyCameraLogger.error(
          "TinyTrafficCounter: JPEG is not supported, use "
          "defaultCameraConfig()");
      return false;
    }
    return begin() && camera_.begin(camera);
  }

  /// Starts the analysis only; pass the frames to process().
  bool begin() {
    if (!config_.isValid()) {
      tiny_camera::TinyCameraLogger.error("TinyTrafficCounter: invalid config");
      return false;
    }
    if (!motion_.begin(config_)) {
      tiny_camera::TinyCameraLogger.error("TinyTrafficCounter: out of memory");
      return false;
    }
    tracker_.begin(config_);
    frames_ = 0;
    bigEndian_ = config_.rgb565Order == Rgb565Order::BigEndian;
    roughnessBig_ = roughnessLittle_ = 0;
    reset();
    return true;
  }

  /// Stops the camera and releases the memory. The counts are kept.
  void end() {
    camera_.end();
    motion_.end();
    tracker_.clear();
  }

  /// Captures and analyses one frame. Call this in loop(), as often as
  /// possible. Returns false if there was no usable frame.
  bool update() {
    tiny_camera::TinyCameraFrame frame = camera_.captureFrame();
    return frame && process(frame);
  }

  /// Analyses a frame captured by the caller.
  bool process(const tiny_camera::TinyCameraFrame &frame) {
    return process(frame.data(), frame.size(), frame.width(), frame.height(),
                   frame.format());
  }

  /**
   * Analyses a picture in memory: GRAYSCALE, RGB565, YUV422 (YUYV) or RGB888.
   * `size` is the number of bytes without padding. The width and height may be
   * anything, but should be the same for all frames.
   */
  bool process(const uint8_t *data, size_t size, size_t width, size_t height,
               pixformat_t format) {
    if (!motion_) {
      tiny_camera::TinyCameraLogger.error(
          "TinyTrafficCounter: begin() was not successful");
      return false;
    }
    const size_t pixels = width * height;
    const size_t pixelBytes = data != nullptr && pixels > 0 ? size / pixels : 0;
    if (format == PIXFORMAT_JPEG || pixelBytes < 1 || pixelBytes > 3 ||
        (format == PIXFORMAT_RGB565 && pixelBytes != 2)) {
      tiny_camera::TinyCameraLogger.error(
          "TinyTrafficCounter: unsupported or incomplete frame");
      return false;
    }
    if (format == PIXFORMAT_RGB565) updateByteOrder(data, width, height);
    fillGrid(data, width, height, pixelBytes, layoutOf(format, pixelBytes));
    frames_++;
    if (!motion_.detect()) {
      tracker_.clear();
      return true;
    }
    tracker_.setNight(motion_.isNight());
    tracker_.update(motion_.blobCount() > 0 ? &motion_.blob(0) : nullptr,
                    motion_.blobCount(),
                    [this](const TrafficTrack &track, TrafficDirection dir) {
                      onCounted(track, dir);
                    });
    return true;
  }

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

  /// The camera, e.g. to flip the picture with camera().sensor().
  tiny_camera::TinyCamera &camera() { return camera_; }
  /// The detected movements of the last frame, for diagnostics.
  const MotionDetector &motion() const { return motion_; }
  /// The vehicles that are currently followed, for diagnostics.
  const VehicleTracker &tracker() const { return tracker_; }

 private:
  enum class PixelLayout : uint8_t {
    Luma,  // the first byte of the pixel: GRAYSCALE and YUYV
    Rgb888,
    Rgb565Big,
    Rgb565Little,
  };

  TrafficConfig config_;
  tiny_camera::TinyCamera camera_;
  MotionDetector motion_;
  VehicleTracker tracker_;
  Callback callback_ = nullptr;
  void *context_ = nullptr;
  bool bigEndian_ = false;
  uint64_t roughnessBig_ = 0;
  uint64_t roughnessLittle_ = 0;
  uint32_t frames_ = 0;
  uint32_t leftToRight_ = 0;
  uint32_t rightToLeft_ = 0;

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

  /// Derived from the pixel size, because the camera drivers do not all define
  /// the same pixel formats.
  PixelLayout layoutOf(pixformat_t format, size_t pixelBytes) const {
    if (format == PIXFORMAT_RGB565) {
      return bigEndian_ ? PixelLayout::Rgb565Big : PixelLayout::Rgb565Little;
    }
    return pixelBytes == 3 ? PixelLayout::Rgb888 : PixelLayout::Luma;
  }

  /**
   * Camera drivers differ in the byte order of RGB565. With the wrong order a
   * picture looks like noise, so the right one is the order that gives the
   * smaller differences between neighbouring pixels. This is measured while the
   * background is being learned.
   */
  void updateByteOrder(const uint8_t *data, size_t width, size_t height) {
    if (config_.rgb565Order != Rgb565Order::Auto || !motion_.isLearning()) {
      return;
    }
    const size_t rowStep = height > 60 ? height / 60 : 1;
    for (size_t y = 0; y < height; y += rowStep) {
      const uint8_t *p = data + y * width * 2;
      for (size_t x = 1; x < width; x++, p += 2) {
        roughnessBig_ += (uint64_t)abs(brightness(p, PixelLayout::Rgb565Big) -
                             brightness(p + 2, PixelLayout::Rgb565Big));
        roughnessLittle_ +=
            (uint64_t)abs(brightness(p, PixelLayout::Rgb565Little) -
                brightness(p + 2, PixelLayout::Rgb565Little));
      }
    }
    const bool big = roughnessBig_ < roughnessLittle_;
    if (big != bigEndian_) {
      bigEndian_ = big;
      relearn();  // what was learned so far is wrong
    }
  }

  /// Brightness of a pixel. Red and blue have the same weight, so that it does
  /// not matter whether the data is RGB or BGR.
  static int brightness(const uint8_t *p, PixelLayout layout) {
    switch (layout) {
      case PixelLayout::Rgb888:
        return (p[0] + 2 * p[1] + p[2]) >> 2;
      case PixelLayout::Rgb565Big:
        return brightness565((p[0] << 8) | p[1]);
      case PixelLayout::Rgb565Little:
        return brightness565((p[1] << 8) | p[0]);
      default:
        return p[0];
    }
  }

  static int brightness565(int pixel) {
    int red = (pixel >> 8) & 0xF8;
    int green = (pixel >> 3) & 0xFC;
    int blue = (pixel << 3) & 0xF8;
    return (red + 2 * green + blue) >> 2;
  }

  /// Reduces the region of interest to the analysis grid. Each cell is the
  /// average of up to 4x4 pixels spread over its area.
  void fillGrid(const uint8_t *data, size_t width, size_t height,
                size_t pixelBytes, PixelLayout layout) {
    const size_t columns = config_.gridWidth;
    const size_t rows = config_.gridHeight;
    const size_t left = width * config_.roiLeft / 100;
    const size_t top = height * config_.roiTop / 100;
    const size_t roiWidth = atLeastOne(width * config_.roiRight / 100 - left);
    const size_t roiHeight = atLeastOne(height * config_.roiBottom / 100 - top);
    const size_t samplesX = samplesPerCell(roiWidth, columns);
    const size_t samplesY = samplesPerCell(roiHeight, rows);
    uint8_t *cell = motion_.input();
    for (size_t row = 0; row < rows; row++) {
      for (size_t column = 0; column < columns; column++) {
        int sum = 0;
        for (size_t sy = 0; sy < samplesY; sy++) {
          size_t y = top + (row * samplesY + sy) * roiHeight / (rows * samplesY);
          const uint8_t *line = data + y * width * pixelBytes;
          for (size_t sx = 0; sx < samplesX; sx++) {
            size_t x = left + (column * samplesX + sx) * roiWidth /
                                  (columns * samplesX);
            sum += brightness(line + x * pixelBytes, layout);
          }
        }
        *cell++ = (uint8_t)(sum / (int)(samplesX * samplesY));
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
