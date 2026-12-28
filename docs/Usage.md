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

## Picture and shape of a vehicle

In the callback, the picture that is being processed is still available. Two methods cut the vehicle out:

| Method | Result |
|---|---|
| `vehicleImage(event, image, margin)` | The part of `image` that shows the vehicle, in its full resolution and format. `margin` is the number of grid cells to add on each side (default 1). |
| `vehicleMask(event)` | The shape: one byte per grid cell, 0 where the road is visible, any other value where the vehicle is |

Both return a `TrafficImage` that points into existing data, so no memory is needed. Copy the rows if you
need them after the callback. They are not adjacent: `pixel(0, y)` is the start of a row.

```C++
void onVehicle(const TrafficEvent &event, void *context) {
  const TrafficImage &image = *static_cast<const TrafficImage *>(context);
  TrafficImage vehicle = counter.vehicleImage(event, image);
  for (size_t y = 0; y < vehicle.height; y++) {
    file.write(vehicle.pixel(0, y), vehicle.rowBytes());
  }
}

// for each picture
counter.setCallback(onVehicle, &image);
counter.process(image);
```

Check `isValid()` of the result if the picture may be invalid. You can also pass another picture of the
same view and moment, e.g. one with a higher resolution. The
[VehicleImage](../examples/VehicleImage) example is a complete sketch.

Limitations:

- The shape is coarse: with the default grid, a vehicle that fills a quarter of the picture width is 20
  cells wide. Parts that look like the road, e.g. windows, are missing, and shadows are included.
- Vehicles that hide each other are in the same picture, and their positions are only estimated.
- In [night mode](DayAndNight.md) only the lights are found, not the vehicle (`event.night` is true). Use
  a larger margin.
- The picture is the one in which the vehicle is counted, so it is near the counting line. It is blurred
  if the exposure time is long.
- The pictures may show number plates and faces. Check the privacy rules that apply to you before you
  store or send them.

## Examples

- [TrafficCounter](../examples/TrafficCounter): prints every vehicle and the totals.
- [TrafficSetup](../examples/TrafficSetup): shows the picture, the detected movements and the frame
  rate as text in the Serial Monitor. Use it to align the camera and to find the right settings.
- [VehicleImage](../examples/VehicleImage): cuts out every counted vehicle and prints its shape.
- [TrafficRedis](../examples/TrafficRedis): adds the vehicles to [statistics](Statistics.md) per minute,
  hour, day, month and weekday in a Redis database. A
  [dashboard](Statistics.md#dashboard) shows them as a web page. Also needs TinyREDIS and TinyNTP.
- [CustomImage](../examples/CustomImage): counts in pictures that do not come from TinyCamera.

All except CustomImage need TinyCamera.
