# Configuration

Change the settings before `begin()`:

```C++
counter.config().roiTop = 30;           // ignore the upper 30 % of the picture
counter.config().minVehicleWidth = 15;  // ignore pedestrians
```

`begin()` returns false if the values are not valid. Sizes and distances are in percent of the analysed
area. The settings are defined in [TrafficTypes.h](../src/TinyTrafficCounter/TrafficTypes.h).

## Picture

| Setting | Default | Meaning |
|---|---|---|
| `roiLeft`, `roiTop`, `roiRight`, `roiBottom` | 0, 0, 100, 100 | Analysed area, in percent of the frame. Exclude trees and pavements. |
| `gridWidth`, `gridHeight` | 80, 60 | Size of the analysis grid |
| `rgb565Order` | `Auto` | Byte order of RGB565 pixels |

## Counting

| Setting | Default | Meaning |
|---|---|---|
| `linePosition` | 50 | Position of the counting line, from the left |
| `minVehicleWidth`, `minVehicleHeight` | 8, 8 | Smallest vehicle |
| `minTravel` | 15 | Distance that a vehicle must have moved |
| `minHits` | 3 | Frames in which a vehicle must have been seen |

## Motion detection

| Setting | Default | Meaning |
|---|---|---|
| `minThreshold`, `maxThreshold` | 10, 40 | Limits of the brightness difference (0-255) that counts as movement. Lower: more sensitive. The same value for both gives a fixed threshold. |
| `noiseFactor` | 5 | The threshold is this many times the measured noise of the grid cell |
| `mergeGap` | 3 | Gaps up to this size are closed. Lower it if close vehicles are counted as one, raise it if one vehicle is counted twice. |
| `warmupFrames` | 30 | Frames used to learn the empty road |
| `backgroundShift` | 5 | The background follows the picture by 1/2^n per frame |
| `foregroundShift` | 9 | The same for covered cells: how quickly a parked vehicle becomes background |
| `sceneChangePercent`, `sceneChangeFrames` | 85, 15 | The road is learned again if more than this part of the picture has changed for this many frames |

## Tracking

| Setting | Default | Meaning |
|---|---|---|
| `maxStepX`, `maxStepY` | 30, 20 | Largest unexpected movement between two frames |
| `maxMissed` | 5 | Frames after which a vehicle that is no longer seen is forgotten |
| `maxOverlapFrames` | 30 | How long vehicles that hide each other are extrapolated |

## Memory

| Setting | Default | Meaning |
|---|---|---|
| `allocate`, `release` | `malloc`, `free` | Functions for the memory of the analysis, e.g. for [PSRAM](HowItWorks.md#psram) |

## Night mode

See [Day and night](DayAndNight.md).

| Setting | Default | Meaning |
|---|---|---|
| `nightMode` | `Auto` | `NightMode::Auto`, `Off` or `On` |
| `nightLevel` | 25 | It is night if the average brightness (0-255) of the background is lower |
| `nightThreshold` | 60 | A light must be this much brighter than the background |
| `nightMinLight` | 2 | Smallest width and height of a light |
| `nightVehicleLength` | 40 | Longest vehicle: lights within this distance belong together |
