#pragma once
/**
 * Configuration, events and small value types of TinyTrafficCounter.
 * This file does not depend on TinyCamera or Arduino.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

namespace tiny_traffic {

/// Driving direction, as seen in the picture.
enum class TrafficDirection : uint8_t { LeftToRight, RightToLeft };

/// Readable name of a direction.
inline const char *toString(TrafficDirection direction) {
  return direction == TrafficDirection::LeftToRight ? "left to right"
                                                    : "right to left";
}

/// Why a function has returned false.
enum class TrafficError : uint8_t {
  None,
  InvalidConfig,
  OutOfMemory,
  NotStarted,
  InvalidImage,
};

/// Readable description of an error.
inline const char *toString(TrafficError error) {
  switch (error) {
    case TrafficError::None:
      return "no error";
    case TrafficError::InvalidConfig:
      return "invalid config";
    case TrafficError::OutOfMemory:
      return "out of memory";
    case TrafficError::NotStarted:
      return "begin() was not successful";
    case TrafficError::InvalidImage:
      return "unsupported or incomplete image";
  }
  return "";
}

/// Byte order of the RGB565 pixels.
enum class Rgb565Order : uint8_t {
  /// Detected from the picture while the background is being learned.
  Auto,
  /// The first byte in memory holds the red bits.
  BigEndian,
  /// The first byte in memory holds the blue bits.
  LittleEndian,
};

/// When the lights of the vehicles are counted instead of the vehicles.
enum class NightMode : uint8_t {
  /// When the picture is darker than nightLevel.
  Auto,
  Off,
  On,
};

/**
 * All settings of the counter. The defaults suit a camera at the side of the
 * road, with vehicles that cross the picture horizontally.
 *
 * Sizes and distances are in percent of the analysed area (the region of
 * interest), so they do not depend on the camera resolution or the grid size.
 */
struct TrafficConfig {
  // --- Analysis grid: every frame is reduced to this many cells. ---
  uint16_t gridWidth = 80;
  uint16_t gridHeight = 60;

  // --- Region of interest, in percent of the frame. ---
  uint8_t roiLeft = 0;
  uint8_t roiTop = 0;
  uint8_t roiRight = 100;
  uint8_t roiBottom = 100;

  // --- Counting. ---
  /// Position of the vertical counting line (0 = left, 100 = right).
  uint8_t linePosition = 50;
  /// A vehicle must have moved at least this far before it is counted.
  uint8_t minTravel = 15;
  /// Smallest vehicle. Raise these to ignore pedestrians and bicycles.
  uint8_t minVehicleWidth = 8;
  uint8_t minVehicleHeight = 8;
  /// A vehicle must have been seen in at least this many frames.
  uint8_t minHits = 3;

  // --- Motion detection. ---
  /// A cell is "moving" if its brightness (0-255) differs from the background
  /// by more than a threshold. This is noiseFactor times the average noise,
  /// measured separately for each cell, within the limits below. Use the same
  /// value for both limits to get a fixed threshold.
  uint8_t minThreshold = 10;
  uint8_t maxThreshold = 40;
  uint8_t noiseFactor = 5;
  /// Frames used to learn the empty road before counting starts.
  uint8_t warmupFrames = 30;
  /// The background follows the picture by 1/2^shift per frame: this value is
  /// for the road ...
  uint8_t backgroundShift = 5;
  /// ... and this one for cells covered by something. It decides how quickly
  /// a parked vehicle becomes part of the background. If it is too small, slow
  /// vehicles leave a trace that can be counted.
  uint8_t foregroundShift = 9;
  /// If more than this percentage of the picture has changed for
  /// sceneChangeFrames frames, the background is learned again.
  uint8_t sceneChangePercent = 85;
  uint8_t sceneChangeFrames = 15;
  /// Gaps up to this size are closed, so that windows do not split a vehicle.
  uint8_t mergeGap = 3;

  // --- Tracking. ---
  /// Largest difference between the expected and the actual position from one
  /// frame to the next.
  uint8_t maxStepX = 30;
  uint8_t maxStepY = 20;
  /// A track is dropped after it was not seen for this many frames.
  uint8_t maxMissed = 5;
  /// How long vehicles that hide each other are extrapolated, in frames.
  uint8_t maxOverlapFrames = 30;

  // --- Night mode: only bright lights are followed. ---
  NightMode nightMode = NightMode::Auto;
  /// Average brightness (0-255) of the background below which it is night. It
  /// is day again when the background is 1.5 times as bright.
  uint8_t nightLevel = 25;
  /// A light must be this much brighter than the background.
  uint8_t nightThreshold = 60;
  /// Smallest width and height of a light.
  uint8_t nightMinLight = 2;
  /// Longest vehicle: lights that follow another one within this distance belong
  /// to the same vehicle, e.g. the tail light.
  uint8_t nightVehicleLength = 40;

  // --- Input. ---
  Rgb565Order rgb565Order = Rgb565Order::Auto;

  // --- Memory: 9 bytes per grid cell, allocated in begin(). ---
  /// Replace this to use other memory, e.g. PSRAM: ps_malloc on the ESP32 or
  /// pmalloc on the RP2350.
  void *(*allocate)(size_t size) = malloc;
  /// Must fit to allocate; free is right for both functions above.
  void (*release)(void *data) = free;

  /// True if the values can be used.
  bool isValid() const {
    return gridWidth >= 16 && gridHeight >= 8 &&
           (uint32_t)gridWidth * gridHeight <= 65535u && roiLeft < roiRight &&
           roiTop < roiBottom && roiRight <= 100 && roiBottom <= 100 &&
           linePosition > 0 && linePosition < 100 && minThreshold > 0 &&
           minThreshold <= maxThreshold && noiseFactor > 0 &&
           nightThreshold > 0 && allocate != nullptr && release != nullptr &&
           backgroundShift <= 8 && foregroundShift <= 10;
  }
};

/// Bounding box in grid cells; right and bottom are inclusive.
struct TrafficBox {
  int16_t left = 0;
  int16_t top = 0;
  int16_t right = 0;
  int16_t bottom = 0;

  int width() const { return right - left + 1; }
  int height() const { return bottom - top + 1; }
  float centerX() const { return (left + right) * 0.5f; }
  float centerY() const { return (top + bottom) * 0.5f; }

  void include(const TrafficBox &other) {
    if (other.left < left) left = other.left;
    if (other.top < top) top = other.top;
    if (other.right > right) right = other.right;
    if (other.bottom > bottom) bottom = other.bottom;
  }
};

/// A connected moving area.
struct TrafficBlob {
  TrafficBox box;
  /// Number of moving cells.
  uint16_t area = 0;
};

/// A vehicle that is followed from frame to frame. Units: grid cells.
struct TrafficTrack {
  uint32_t id = 0;
  /// Last known extent; not updated while vehicles hide each other.
  TrafficBox box;
  /// Current center.
  float x = 0;
  float y = 0;
  /// Speed in cells per frame; positive is to the right.
  float vx = 0;
  float vy = 0;
  /// Where the track started or turned around last.
  float turnX = 0;
  /// Side of the line from which the next crossing is expected.
  bool onLeft = true;
  /// Largest size seen so far.
  uint16_t maxWidth = 0;
  uint16_t maxHeight = 0;
  uint16_t hits = 0;
  uint8_t missed = 0;
  uint8_t overlapFrames = 0;
  /// True once the vehicle has crossed the line.
  bool counted = false;
  /// Night mode: a light of a vehicle that was counted with another light.
  bool secondary = false;
};

/// Reported once for every counted vehicle.
struct TrafficEvent {
  TrafficDirection direction = TrafficDirection::LeftToRight;
  /// Number of the vehicle, unique since begin().
  uint32_t trackId = 0;
  /// Number of the analysed frame, counted since begin().
  uint32_t frame = 0;
  /// Extent in grid cells; estimated while vehicles hide each other. At night,
  /// the extent of the light.
  TrafficBox box;
  /// Speed in percent of the picture width per frame, always positive.
  float speed = 0;
  /// True if the vehicle was counted by its lights.
  bool night = false;
};

}  // namespace tiny_traffic
