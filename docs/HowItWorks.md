# How it works

1. Each frame is reduced to a grid of 80x60 brightness values.
2. Cells that differ from the [learned background](#the-background) are marked as moving. The threshold
   adapts to the noise of each cell. In [night mode](DayAndNight.md) only bright lights are marked.
3. Connected cells are grouped into blobs, and the parts of one vehicle are joined.
4. The blobs are tracked from frame to frame. If several tracks end up in one blob, these vehicles hide
   each other: they are extrapolated with their last speed until they are separate again.
5. A vehicle is counted when its center crosses a vertical line and it has moved far enough.

| File | Content |
|---|---|
| [TinyTrafficCounter.h](../src/TinyTrafficCounter.h) | The counter itself: step 1, counts and events |
| [TrafficImage.h](../src/TinyTrafficCounter/TrafficImage.h) | Description of a picture in memory |
| [MotionDetector.h](../src/TinyTrafficCounter/MotionDetector.h) | Steps 2 and 3, night detection |
| [VehicleTracker.h](../src/TinyTrafficCounter/VehicleTracker.h) | Steps 4 and 5 |
| [TrafficTypes.h](../src/TinyTrafficCounter/TrafficTypes.h) | Settings, events and errors |
| [TrafficBuffer.h](../src/TinyTrafficCounter/TrafficBuffer.h) | Memory, see [PSRAM](#psram) |

## The background

Each grid cell has its own background brightness.

**Learning:** during the first 30 frames (`warmupFrames`) it is the average of all frames so far. Nothing
is counted during this time.

**Afterwards** it is updated in every frame. The speed depends on whether the cell is covered:

| Cell | Change per frame | Effect |
|---|---|---|
| Still | 1/32 of the difference (`backgroundShift` = 5) | Follows the light and slow shadows |
| Moving | 1/512 of the difference (`foregroundShift` = 9), at most 0.125 brightness levels | Hardly changes while a vehicle passes |

The limit of 0.125 (`minThreshold` / 80) keeps the trace of a slow vehicle below the threshold if it
covers a cell for up to 80 frames.

A parked vehicle slowly becomes part of the background: with a contrast of 70 brightness levels this
takes about 1000 frames. When it leaves, the uncovered road is marked as moving for a similar time.
This area stands still, so it is not counted.

**Changes of the whole picture**, e.g. by the automatic exposure, are the median change of all still
cells. This value is subtracted before the comparison, and all cells adapt to it at the fast rate.

**The road is learned again** if more than 85 % of the cells are moving for 15 frames
(`sceneChangePercent`, `sceneChangeFrames`), after `counter.relearn()`, or if the detected byte order of
RGB565 changes during learning.

All of this is measured in frames, not in seconds: at 5 frames/s the background adapts five times slower
than at 25 frames/s. With a slow camera, lower the two shift values; each step doubles the speed.

## Memory

The analysis needs 9 bytes per grid cell (43.2 KB with the default grid), allocated in `begin()`, about
2.5 KB for the object. The picture needs additional memory, e.g. 38.4 KB for a camera with 160x120 RGB565.
A smaller grid saves memory, e.g. 64x48 needs 27.6 KB. Nothing is allocated after `begin()`.

### PSRAM

Both the analysis and the frame buffer can be placed in PSRAM. Enable the PSRAM of your board in the
Arduino Tools menu, if there is a setting for it, and change this before calling `begin()` of the counter
and of the camera:

```C++
counter.config().allocate = ps_malloc;   // ESP32
counter.config().allocate = pmalloc;     // Pico: RP2350 boards with PSRAM
config.fb_location = CAMERA_FB_IN_PSRAM; // TinyCamera: the frame buffer
```

- `begin()` returns false if there is no PSRAM or if it is full.
- ESP32: if PSRAM is enabled, the Arduino core already places blocks of more than 4 KB there. This is
  the case for all blocks of the default grid, so `ps_malloc` is only needed to enforce it.
- Pico: without `pmalloc` the internal RAM is used. The RP2040 does not support PSRAM.
- PSRAM is slower than the internal RAM. If there is enough internal RAM, use it for the analysis and
  move only the frame buffer. To enforce this on the ESP32, use a function that calls
  `heap_caps_malloc(size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)`.

For other memory, set `allocate` and the matching `release` function.
