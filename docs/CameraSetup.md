# Camera setup

## Placing the camera

- Look at the road from the side, so that vehicles cross the picture horizontally.
- Mount the camera firmly. Movements of the camera look like traffic.
- A higher position is better: vehicles in different lanes then hide each other less.
- Each vehicle must be visible in several frames, so a high frame rate and a wide view help with fast
  traffic. From one frame to the next, a vehicle may move by up to 30 % of the picture width
  (`maxStepX`).
- The first 30 frames are used to learn the empty road. Nothing is counted during this time.
- If the picture is mirrored, the directions are swapped. Correct this with
  `counter.camera().sensor()->set_hmirror(...)` if your sensor supports it.

The [TrafficSetup](../examples/TrafficSetup) example shows what the counter sees.

## Multiple vehicles

Up to 16 vehicles are followed at the same time, in both directions. Vehicles that hide each other for
a moment, for example in opposite lanes, are extrapolated until they are separate again.

Vehicles are counted as one if they look like a single object from the moment they enter the picture
until they leave it: if they drive side by side and overlap in the picture, if one overtakes the other
while entering, or if the gap between them is only a few percent of the picture width.

## Limitations

- Everything that is large enough is counted: the library does not know what a vehicle is.
- Long shadows can join vehicles in neighbouring lanes.
- A vehicle that turns around and crosses the line again is counted in both directions.
- Vehicles with nearly the same brightness as the road may be missed.
- See also the limits of the [night mode](DayAndNight.md#limits).
