#pragma once
/**
 * Finds moving areas: compares a small grayscale grid with a slowly adapting
 * background and groups the differing cells into blobs.
 */

#include <stdlib.h>
#include <string.h>

#include "TrafficBuffer.h"
#include "TrafficTypes.h"

namespace tiny_traffic {

/**
 * Background subtraction and blob detection. Memory: 9 bytes per grid cell
 * (43.2 KB for 80x60), allocated once in begin().
 */
class MotionDetector {
 public:
  static constexpr int kMaxBlobs = 24;

  /// Allocates the buffers. Returns false if there is not enough memory.
  bool begin(const TrafficConfig &config) {
    end();
    config_ = config;
    width_ = config.gridWidth;
    height_ = config.gridHeight;
    size_t cells = cellCount();
    if (!resize(gray_) || !resize(previous_) || !resize(mask_) ||
        !resize(background_) || !resize(noise_) || !resize(stack_)) {
      end();
      return false;
    }
    memset(gray_.get(), 0, cells);
    relearn();
    return true;
  }

  void end() {
    gray_.clear();
    previous_.clear();
    mask_.clear();
    background_.clear();
    noise_.clear();
    stack_.clear();
    blobCount_ = 0;
  }

  explicit operator bool() const { return (bool)gray_; }

  /// Forgets the background and learns it again from the next frames.
  void relearn() {
    if (mask_) memset(mask_.get(), 0, cellCount());
    learned_ = 0;
    offset_ = 0;
    changedFrames_ = 0;
    blobCount_ = 0;
  }

  /// The input: fill this with width() * height() values, then call detect().
  uint8_t *input() { return gray_.get(); }

  /// Analyses the input. Returns false while the background is being learned.
  bool detect() {
    blobCount_ = 0;
    if (learned_ == 0 || learned_ < config_.warmupFrames) {
      learnBackground();
      return false;
    }
    const int lastOffset = offset_;
    offset_ = brightnessOffset();
    size_t changed = subtractBackground(offset_ - lastOffset);
    updateNight();
    if (changed * 100 > cellCount() * config_.sceneChangePercent) {
      // Not a vehicle: the light or the camera position has changed.
      if (++changedFrames_ >= config_.sceneChangeFrames) {
        relearn();
        return false;
      }
    } else {
      changedFrames_ = 0;
    }
    removeNoise();
    findBlobs();
    mergeBlobs();
    return true;
  }

  int width() const { return width_; }
  int height() const { return height_; }
  bool isLearning() const { return learned_ == 0 || learned_ < config_.warmupFrames; }

  /// True if only lights are detected, see NightMode.
  bool isNight() const { return night_; }

  int blobCount() const { return blobCount_; }
  const TrafficBlob &blob(int index) const { return blobs_[index]; }

  /// Brightness of a cell in the last frame.
  uint8_t gray(int x, int y) const { return gray_[y * width_ + x]; }
  /// Brightness difference that makes this cell "moving" while the light does
  /// not change.
  int threshold(int x, int y) const {
    int value = noise_[y * width_ + x] * config_.noiseFactor / 256;
    return (int)clamp(value, config_.minThreshold, config_.maxThreshold);
  }
  /// True if the cell differs from the background.
  bool isMoving(int x, int y) const { return mask_[y * width_ + x] != 0; }
  /// All cells, row by row: 0 if the cell is not moving. nullptr before begin().
  const uint8_t *mask() const { return mask_.get(); }

 private:
  // Values in mask_. Blob detection turns kMoving into kVisited.
  static constexpr uint8_t kStill = 0;
  static constexpr uint8_t kMoving = 1;
  static constexpr uint8_t kVisited = 2;
  static constexpr uint8_t kNoise = 3;

  TrafficConfig config_;
  int width_ = 0;
  int height_ = 0;
  TrafficBuffer<uint8_t> gray_;
  TrafficBuffer<uint8_t> previous_;  // gray_ of the last frame
  TrafficBuffer<uint8_t> mask_;
  TrafficBuffer<uint16_t> background_;  // 8.8 fixed point
  TrafficBuffer<uint16_t> noise_;  // standard noise, 8.8 fixed point
  TrafficBuffer<uint16_t> stack_;
  uint16_t histogram_[511];
  TrafficBlob blobs_[kMaxBlobs];
  int blobCount_ = 0;
  int offset_ = 0;
  uint8_t changedFrames_ = 0;
  uint8_t learned_ = 0;
  bool night_ = false;

  template <typename T>
  bool resize(TrafficBuffer<T> &buffer) const {
    return buffer.resize(cellCount(), config_.allocate, config_.release);
  }

  size_t cellCount() const { return (size_t)width_ * height_; }

  int difference(size_t i) const { return gray_[i] - (background_[i] >> 8); }

  /// Mean brightness and mean noise over the warm-up frames.
  void learnBackground() {
    learned_++;
    for (size_t i = 0; i < cellCount(); i++) {
      int32_t value = (int32_t)gray_[i] << 8;
      int32_t old = learned_ == 1 ? value : background_[i];
      int32_t noise = learned_ == 1 ? 0 : noise_[i];
      background_[i] = (uint16_t)(old + (value - old) / learned_);
      if (learned_ > 1) noise += (noiseOf(i, 0) - noise) / (learned_ - 1);
      noise_[i] = (uint16_t)noise;
      previous_[i] = gray_[i];
    }
    if (!isLearning()) updateNight();
  }

  /**
   * Automatic exposure and clouds change the brightness of the whole picture.
   * This is the median change of the cells that did not move in the last
   * frame, so that a large vehicle does not influence it.
   */
  int brightnessOffset() {
    memset(histogram_, 0, sizeof(histogram_));
    size_t count = 0;
    for (size_t i = 0; i < cellCount(); i++) {
      if (mask_[i] != kStill) continue;
      histogram_[difference(i) + 255]++;
      count++;
    }
    if (count < cellCount() / 10) return offset_;
    size_t sum = 0;
    int bin = 0;
    while (bin < 510 && (sum += histogram_[bin]) * 2 < count) bin++;
    return bin - 255;
  }

  /// Noise of a cell in this frame. It is measured from frame to frame, because
  /// the inside of a vehicle, unlike noise, hardly changes between two frames.
  /// The factor 0.71 converts the difference of two values to that of one.
  int32_t noiseOf(size_t i, int step) const {
    return abs(gray_[i] - previous_[i] - step) * 181;
  }

  /// Decides whether it is night. The background is used, so that headlights
  /// have no influence.
  void updateNight() {
    if (config_.nightMode != NightMode::Auto) {
      night_ = config_.nightMode == NightMode::On;
      return;
    }
    uint32_t sum = 0;
    for (size_t i = 0; i < cellCount(); i++) sum += background_[i] >> 8;
    const uint32_t level = sum / cellCount();
    if (level < config_.nightLevel) night_ = true;
    // Two different limits, so that it does not switch all the time.
    if (level * 2 > config_.nightLevel * 3u) night_ = false;
  }

  static int32_t clamp(int32_t value, int32_t low, int32_t high) {
    return value < low ? low : (value > high ? high : value);
  }

  /// Updates mask_, the background and the noise; returns the number of moving
  /// cells.
  /// `step` is the change of the light since the last frame.
  size_t subtractBackground(int step) {
    size_t changed = 0;
    const int32_t slow = 1 << config_.foregroundShift;
    const int32_t fast = 1 << config_.backgroundShift;
    const int32_t common = (int32_t)offset_ * 256;
    const int32_t minNoise = config_.minThreshold * 256 / config_.noiseFactor;
    const int32_t maxNoise = config_.maxThreshold * 256 / config_.noiseFactor;
    // A change of the light does not have the same effect everywhere: be less
    // sensitive until the background has adapted to it.
    const int32_t lightChange = abs(common) / 2;
    // The trace that a vehicle leaves in the background stays below the
    // threshold if the vehicle covers a cell for up to 80 frames.
    const int32_t maxStep = config_.minThreshold * 256 / 80;
    const int32_t nightThreshold = config_.nightThreshold * 256;
    for (size_t i = 0; i < cellCount(); i++) {
      const int32_t exact = ((int32_t)gray_[i] << 8) - background_[i];
      const int32_t deviation = abs(exact - common);
      int32_t noise = clamp(noise_[i], minNoise, maxNoise);
      bool moving = deviation > noise * config_.noiseFactor + lightChange;
      // At night only lights matter, not what they illuminate faintly.
      if (night_) moving = moving && exact - common > nightThreshold;
      mask_[i] = moving ? kMoving : kStill;
      if (moving) changed++;
      int32_t delta = moving ? common / fast + clamp((exact - common) / slow, -maxStep, maxStep)
                             : exact / fast;
      background_[i] = (uint16_t)clamp(background_[i] + delta, 0, 0xFFFF);
      // Limited, so that the edges of passing vehicles have little influence.
      noise += (clamp(noiseOf(i, step), 0, 2 * noise) - noise) / fast;
      noise_[i] = (uint16_t)noise;
      previous_[i] = gray_[i];
    }
    return changed;
  }

  /// Marks moving cells with fewer than two moving neighbours as noise.
  void removeNoise() {
    for (int y = 0; y < height_; y++) {
      for (int x = 0; x < width_; x++) {
        uint8_t &cell = mask_[y * width_ + x];
        if (cell != kMoving) continue;
        int neighbours = 0;
        for (int ny = y - 1; ny <= y + 1; ny++) {
          for (int nx = x - 1; nx <= x + 1; nx++) {
            if (nx < 0 || ny < 0 || nx >= width_ || ny >= height_) continue;
            // kNoise was moving as well: the result is independent of the order.
            if (mask_[ny * width_ + nx] != kStill) neighbours++;
          }
        }
        if (neighbours < 3) cell = kNoise;  // the cell itself is included
      }
    }
    for (size_t i = 0; i < cellCount(); i++) {
      if (mask_[i] == kNoise) mask_[i] = kStill;
    }
  }

  void findBlobs() {
    for (int y = 0; y < height_; y++) {
      for (int x = 0; x < width_; x++) {
        if (mask_[y * width_ + x] == kMoving) addBlob(fill(x, y));
      }
    }
  }

  /// Collects all cells connected to (x, y). Every cell is pushed only once,
  /// so the stack cannot overflow.
  TrafficBlob fill(int x, int y) {
    TrafficBlob blob;
    blob.box.left = blob.box.right = (int16_t)x;
    blob.box.top = blob.box.bottom = (int16_t)y;
    size_t depth = 0;
    push(x, y, depth);
    while (depth > 0) {
      int index = stack_[--depth];
      int cx = index % width_;
      int cy = index / width_;
      TrafficBox cell;
      cell.left = cell.right = (int16_t)cx;
      cell.top = cell.bottom = (int16_t)cy;
      blob.box.include(cell);
      blob.area++;
      for (int ny = cy - 1; ny <= cy + 1; ny++) {
        for (int nx = cx - 1; nx <= cx + 1; nx++) push(nx, ny, depth);
      }
    }
    return blob;
  }

  void push(int x, int y, size_t &depth) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
    int index = y * width_ + x;
    if (mask_[index] != kMoving) return;
    mask_[index] = kVisited;
    stack_[depth++] = (uint16_t)index;
  }

  /// Keeps the largest blobs.
  void addBlob(const TrafficBlob &blob) {
    if (blob.area < 4) return;
    if (blobCount_ < kMaxBlobs) {
      blobs_[blobCount_++] = blob;
      return;
    }
    int smallest = 0;
    for (int i = 1; i < kMaxBlobs; i++) {
      if (blobs_[i].area < blobs_[smallest].area) smallest = i;
    }
    if (blob.area > blobs_[smallest].area) blobs_[smallest] = blob;
  }

  /// Joins the parts of a vehicle, then drops what is too small to follow.
  void mergeBlobs() {
    bool merged = true;
    while (merged) {
      merged = false;
      for (int i = 0; i < blobCount_; i++) {
        for (int j = blobCount_ - 1; j > i; j--) {
          if (!belongTogether(blobs_[i].box, blobs_[j].box)) continue;
          blobs_[i].box.include(blobs_[j].box);
          blobs_[i].area = (uint16_t)(blobs_[i].area + blobs_[j].area);
          blobs_[j] = blobs_[--blobCount_];
          merged = true;
        }
      }
    }
    if (night_) return;  // lights are small
    // A quarter of the smallest vehicle: it may still be entering the picture.
    int minArea = (width_ * config_.minVehicleWidth / 100) *
                  (height_ * config_.minVehicleHeight / 100) / 4;
    for (int i = blobCount_ - 1; i >= 0; i--) {
      if (blobs_[i].area < minArea) blobs_[i] = blobs_[--blobCount_];
    }
  }

  bool belongTogether(const TrafficBox &a, const TrafficBox &b) const {
    // Empty cells between the boxes; negative if they overlap.
    int gapX = (a.left > b.left ? a.left : b.left) -
               (a.right < b.right ? a.right : b.right) - 1;
    int gapY = (a.top > b.top ? a.top : b.top) -
               (a.bottom < b.bottom ? a.bottom : b.bottom) - 1;
    if (gapY < 0) return gapX <= width_ * config_.mergeGap / 100;
    // One above the other, e.g. roof and body: must share half of the width.
    int narrow = a.width() < b.width() ? a.width() : b.width();
    return gapY <= height_ * config_.mergeGap / 100 && -gapX * 2 >= narrow;
  }
};

}  // namespace tiny_traffic
