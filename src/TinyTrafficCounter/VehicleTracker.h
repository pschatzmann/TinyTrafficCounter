#pragma once
/**
 * Follows the moving areas from frame to frame and reports a vehicle
 * when its center has crossed the counting line.
 */

#include <math.h>
#include <stdlib.h>

#include "TrafficTypes.h"

namespace tiny_traffic {

class VehicleTracker {
 public:
  static constexpr int kMaxTracks = 16;

  void begin(const TrafficConfig &config) {
    config_ = config;
    lineX_ = config.gridWidth * config.linePosition / 100.0f - 0.5f;
    clear();
    nextId_ = 1;
  }

  /// Forgets all vehicles that are currently in the picture.
  void clear() { trackCount_ = 0; }

  /// Night mode: the blobs are lights, of which a vehicle can have several.
  void setNight(bool night) { night_ = night; }

  /**
   * Processes the blobs of one frame. `onCounted(const TrafficTrack &,
   * TrafficDirection)` is called for every vehicle that is counted.
   */
  template <typename Callback>
  void update(const TrafficBlob *blobs, int blobCount, Callback onCounted) {
    if (blobCount > kMaxBlobs) blobCount = kMaxBlobs;
    assign(blobs, blobCount);
    resolveOverlaps(blobs, blobCount);

    for (int i = 0; i < trackCount_; i++) {
      TrafficTrack &track = tracks_[i];
      int blob = blobOf_[i];
      if (blob < 0) {
        track.missed++;
        extrapolate(track);
      } else if (members_[blob] > 1) {
        track.missed = 0;
        track.overlapFrames++;
        extrapolate(track);
      } else {
        follow(track, blobs[blob].box);
      }
      // Never count a vehicle that is only assumed to be there.
      if (blob >= 0) count(track, onCounted);
    }
    removeLostTracks();
    for (int b = 0; b < blobCount; b++) {
      if (members_[b] == 0) startTrack(blobs[b].box);
    }
  }

  int trackCount() const { return trackCount_; }
  const TrafficTrack &track(int index) const { return tracks_[index]; }

 private:
  static constexpr int kMaxBlobs = 32;

  TrafficConfig config_;
  float lineX_ = 0;
  TrafficTrack tracks_[kMaxTracks];
  int trackCount_ = 0;
  uint32_t nextId_ = 1;
  bool night_ = false;
  int8_t blobOf_[kMaxTracks];   // blob of each track, -1: none
  uint8_t members_[kMaxBlobs];  // number of tracks of each blob

  /// Matches tracks and blobs one to one, the best pairs first.
  void assign(const TrafficBlob *blobs, int blobCount) {
    for (int i = 0; i < trackCount_; i++) blobOf_[i] = -1;
    for (int b = 0; b < blobCount; b++) members_[b] = 0;
    while (true) {
      float best = INFINITY;
      int bestTrack = -1;
      int bestBlob = -1;
      for (int i = 0; i < trackCount_; i++) {
        if (blobOf_[i] >= 0) continue;
        for (int b = 0; b < blobCount; b++) {
          if (members_[b] > 0) continue;
          float value = cost(tracks_[i], blobs[b].box);
          if (value < best) {
            best = value;
            bestTrack = i;
            bestBlob = b;
          }
        }
      }
      if (bestTrack < 0) return;
      blobOf_[bestTrack] = (int8_t)bestBlob;
      members_[bestBlob] = 1;
    }
  }

  /// Distance between the expected position and the blob; INFINITY if the
  /// blob cannot be this vehicle.
  float cost(const TrafficTrack &track, const TrafficBox &box) const {
    float dx = fabsf(box.centerX() - (track.x + track.vx));
    float dy = fabsf(box.centerY() - (track.y + track.vy));
    if (dx > config_.gridWidth * config_.maxStepX / 100.0f ||
        dy > config_.gridHeight * config_.maxStepY / 100.0f) {
      return INFINITY;
    }
    // A moving vehicle does not jump back: this is another one.
    float step = box.centerX() - track.x;
    if (fabsf(track.vx) >= 1 && step * track.vx < 0 && fabsf(step) > 3) {
      return INFINITY;
    }
    return dx + 2 * dy + 0.25f * abs(box.width() - track.box.width());
  }

  /**
   * Vehicles that hide each other form a single blob. Tracks without a blob of
   * their own that are expected inside a blob become additional members of it.
   */
  void resolveOverlaps(const TrafficBlob *blobs, int blobCount) {
    for (int i = 0; i < trackCount_; i++) {
      if (blobOf_[i] >= 0) continue;
      float x = tracks_[i].x + tracks_[i].vx;
      float y = tracks_[i].y + tracks_[i].vy;
      for (int b = 0; b < blobCount; b++) {
        const TrafficBox &box = blobs[b].box;
        if (x < box.left || x > box.right || y < box.top || y > box.bottom) {
          continue;
        }
        blobOf_[i] = (int8_t)b;
        members_[b]++;
        break;
      }
    }
    // A track that has just started is not another vehicle but a part of this
    // one, e.g. the front and the rear of a truck that have grown together.
    for (int i = trackCount_ - 1; i >= 0; i--) {
      int b = blobOf_[i];
      if (b < 0 || members_[b] < 2) continue;
      if (tracks_[i].hits < config_.minHits && !isOldest(i)) {
        members_[b]--;
        remove(i);
      }
    }
  }

  /// True if no other track of the same blob has been seen more often.
  bool isOldest(int index) const {
    for (int i = 0; i < trackCount_; i++) {
      if (i == index || blobOf_[i] != blobOf_[index]) continue;
      if (tracks_[i].hits > tracks_[index].hits ||
          (tracks_[i].hits == tracks_[index].hits && i < index)) {
        return false;
      }
    }
    return true;
  }

  void extrapolate(TrafficTrack &track) {
    track.x += track.vx;
    track.y += track.vy;
  }

  void follow(TrafficTrack &track, const TrafficBox &box) {
    float dx = box.centerX() - track.x;
    float dy = box.centerY() - track.y;
    // After an overlap the step corrects the extrapolation; it is no speed.
    if (track.overlapFrames == 0 && track.missed == 0) {
      bool first = track.hits <= 1;
      track.vx = first ? dx : (track.vx + dx) / 2;
      track.vy = first ? dy : (track.vy + dy) / 2;
    }
    track.x = box.centerX();
    track.y = box.centerY();
    track.box = box;
    if (box.width() > track.maxWidth) track.maxWidth = (uint16_t)box.width();
    if (box.height() > track.maxHeight) track.maxHeight = (uint16_t)box.height();
    if (track.hits < UINT16_MAX) track.hits++;
    track.missed = 0;
    track.overlapFrames = 0;
  }

  /**
   * Counts a track when it has crossed the line and is at least minTravel away
   * from its turning point (or start). A track can be counted again on its way
   * back: usually this is a vehicle that has entered the picture just where
   * another one was leaving it, and has taken over its track.
   */
  template <typename Callback>
  void count(TrafficTrack &track, Callback &onCounted) {
    const bool fromLeft = track.onLeft;
    if (fromLeft ? track.x < track.turnX : track.x > track.turnX) {
      track.turnX = track.x;
    }
    bool crossed = fromLeft ? track.x >= lineX_ : track.x <= lineX_;
    if (!crossed || track.hits < config_.minHits) return;
    const int minWidth = night_ ? config_.nightMinLight : config_.minVehicleWidth;
    const int minHeight =
        night_ ? config_.nightMinLight : config_.minVehicleHeight;
    if (track.maxWidth * 100 < minWidth * config_.gridWidth ||
        track.maxHeight * 100 < minHeight * config_.gridHeight) {
      return;
    }
    if (fabsf(track.x - track.turnX) * 100 <
        (float)config_.minTravel * config_.gridWidth) {
      return;
    }
    if (track.counted) track.id = nextId_++;  // another vehicle
    track.counted = true;
    track.turnX = track.x;
    track.onLeft = !fromLeft;
    track.secondary = night_ && followsCountedLight(track, fromLeft);
    if (track.secondary) return;
    onCounted(track, fromLeft ? TrafficDirection::LeftToRight
                              : TrafficDirection::RightToLeft);
  }

  /// True if a light that has already been counted drives ahead of this one, in
  /// the same lane, with the same speed and within the length of a vehicle.
  bool followsCountedLight(const TrafficTrack &track, bool toRight) const {
    for (int i = 0; i < trackCount_; i++) {
      const TrafficTrack &other = tracks_[i];
      if (&other == &track || !other.counted || other.secondary) continue;
      // The rear edges are compared: the front edge of a headlight is the end of
      // its beam on the road.
      const float shift = (other.box.width() - track.box.width()) * 0.5f;
      const float ahead =
          (toRight ? other.x - track.x : track.x - other.x) - shift;
      if (ahead > 0 &&
          ahead * 100 < (float)config_.nightVehicleLength * config_.gridWidth &&
          fabsf(other.y - track.y) * 100 <
              (float)config_.maxStepY * config_.gridHeight &&
          fabsf(other.vx - track.vx) <= 1 + fabsf(track.vx) / 2) {
        return true;
      }
    }
    return false;
  }

  void removeLostTracks() {
    for (int i = trackCount_ - 1; i >= 0; i--) {
      const TrafficTrack &track = tracks_[i];
      bool outside = track.x < 0 || track.x > config_.gridWidth - 1;
      if (outside || track.missed > config_.maxMissed ||
          track.overlapFrames > config_.maxOverlapFrames) {
        remove(i);
      }
    }
  }

  void remove(int index) {
    trackCount_--;
    tracks_[index] = tracks_[trackCount_];
    blobOf_[index] = blobOf_[trackCount_];
  }

  void startTrack(const TrafficBox &box) {
    if (trackCount_ >= kMaxTracks) return;
    TrafficTrack track;
    track.id = nextId_++;
    track.box = box;
    track.x = track.turnX = box.centerX();
    track.onLeft = track.x < lineX_;
    track.y = box.centerY();
    track.maxWidth = (uint16_t)box.width();
    track.maxHeight = (uint16_t)box.height();
    track.hits = 1;
    tracks_[trackCount_++] = track;
  }
};

}  // namespace tiny_traffic
