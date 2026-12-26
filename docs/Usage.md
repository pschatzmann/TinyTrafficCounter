# Usage

## Counting

`begin()` allocates the memory and starts learning the empty road, `process(image)` analyses one picture.
Call `process()` for as many pictures per second as possible. [Image sources](ImageSources.md) describes
how to provide them.

| Method | Meaning |
|---|---|
| `leftToRight()`, `rightToLeft()`, `total()` | The counts |
| `reset()` | Sets the counts to zero |
| `isLearning()` | True while the empty road is being learned; nothing is counted then |
| `relearn()` | Learns the empty road again, e.g. after the camera was moved |
| `isNight()` | True while the lights of the vehicles are counted, see [Day and night](DayAndNight.md) |
| `error()` | Why `begin()` or `process()` returned false; `toString(counter.error())` is a readable text |
| `end()` | Releases the memory; the counts are kept |
| `config()` | The settings, see [Configuration](Configuration.md) |

`begin()` also sets the counts to zero. Call it again after you have changed the settings.

For diagnostics, `motion()` returns the detected movements and `tracker()` the vehicles that are currently
followed. The [TrafficSetup](../examples/TrafficSetup) example uses both.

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

## Examples

- [TrafficCounter](../examples/TrafficCounter): prints every vehicle and the totals.
- [TrafficSetup](../examples/TrafficSetup): shows the picture, the detected movements and the frame
  rate as text in the Serial Monitor. Use it to align the camera and to find the right settings.
- [CustomImage](../examples/CustomImage): counts in pictures that do not come from TinyCamera.

The first two need TinyCamera.
