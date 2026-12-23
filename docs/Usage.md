# Usage

## Counting

`begin(camera)` starts the camera, `update()` captures and analyses one frame. Call `update()` as often
as possible.

| Method | Meaning |
|---|---|
| `leftToRight()`, `rightToLeft()`, `total()` | The counts |
| `reset()` | Sets the counts to zero |
| `isLearning()` | True while the empty road is being learned; nothing is counted then |
| `relearn()` | Learns the empty road again, e.g. after the camera was moved |
| `isNight()` | True while the lights of the vehicles are counted, see [Day and night](DayAndNight.md) |
| `config()` | The settings, see [Configuration](Configuration.md) |

`defaultCameraConfig()` selects RGB565 with 160x120 pixels. Only the pins must be added: use a preset
from `TinyCameraPins.h` or set the `pin_...` fields.

## Events

A callback is called for every counted vehicle:

```C++
void onVehicle(const TrafficEvent &event, void *context) {
  Serial.print(toString(event.direction));
  Serial.print(", speed: ");
  Serial.println(event.speed);  // percent of the picture width per frame
}

counter.setCallback(onVehicle);
```

`TrafficEvent` also contains the number of the vehicle and of the frame, the position in the analysis
grid, and whether it was counted at night. The second parameter of `setCallback()` is passed on as
`context`.

## Using your own camera or pictures

Call `begin()` without parameters and pass each TinyCamera frame to `process(frame)`, or a picture in
memory to `process(data, size, width, height, format)`.

Grayscale, RGB565, YUV422 (YUYV) and RGB888 are supported, but not JPEG. The byte order of RGB565
differs between camera drivers; it is detected from the picture.

## Examples

- [TrafficCounter](../examples/TrafficCounter): prints every vehicle and the totals.
- [TrafficSetup](../examples/TrafficSetup): shows the picture, the detected movements and the frame
  rate as text in the Serial Monitor. Use it to align the camera and to find the right settings.
