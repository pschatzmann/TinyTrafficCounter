# Day and night

## Changing light

- The background follows slow changes such as dusk, dawn and moving shadows, see
  [how the background is updated](HowItWorks.md#the-background).
- Changes of the whole picture (automatic exposure, clouds) are measured in every frame and
  compensated. While such a change is going on, the detection is less sensitive.
- If nearly the whole picture has changed for a while, the road is learned again.
- The threshold adapts to the noise of each grid cell: it is sensitive in a clear picture and tolerant
  in a noisy one, such as at night with a high sensor gain.

## Night mode

On a road without street lamps the camera sees the lights of the vehicles instead of the vehicles. The
night mode therefore only follows bright lights:

- Weak reflections on the road are ignored (`nightThreshold`).
- Small lights are accepted; `minVehicleWidth` and `minVehicleHeight` are not used.
- A vehicle is counted with its first light, usually the headlight. Lights that follow it in the same
  lane with the same speed, within `nightVehicleLength`, are not counted again.

It is switched on when the average brightness of the background is below `nightLevel`, and off when it
is 1.5 times as bright. With street lamps the picture is usually brighter than that, and the vehicles
are counted as during the day. `counter.isNight()` returns the current mode.

If the detection does not fit your camera, change `nightLevel`, or select the mode yourself, for
example by the time of day (the change takes effect with the next `begin()`):

```C++
counter.config().nightMode = NightMode::On;
```

## Twilight

The change from day to night needs no action: the background follows the light, and the night mode is
switched on when it is dark enough. In the simulated tests every vehicle is counted from daylight to a
road with street lamps (720 frames) and to complete darkness (1120 frames). Real twilight is much
slower, but it has not been tested with a real camera yet. For dawn, only the switch back to the day
mode is tested, not the counting during the transition.

Errors are most likely in these situations:

- **Shortly before the night mode is switched on:** dark vehicles have little contrast, and large glare
  around a tail light can be counted as a second vehicle.
- **While the mode changes:** a vehicle that is in the picture at this moment may be missed or counted
  twice.
- **Low sun:** long shadows can join vehicles in neighbouring lanes, and glare can hide them.
- **Automatic exposure:** the sensor may keep the picture bright, so that the night mode starts late or
  not at all.

To check this on your road, run the [TrafficSetup](../examples/TrafficSetup) example at dusk and compare
the areas marked with `#` with the vehicles. If the night mode starts too late, increase `nightLevel`;
if it starts too early, decrease it.

## Limits

- `nightVehicleLength` must be longer than the longest vehicle, but shorter than the distance from one
  headlight to the next. Longer vehicles are counted twice, closer ones as one.
- Vehicles without lights are not counted in night mode.
- Glare and reflections on wet roads can join or split lights.
- A sensor with automatic exposure may brighten a dark scene so much that night is not detected.
- Long exposure times lower the frame rate and blur the vehicles. Limit the exposure with
  `counter.camera().sensor()` if your sensor supports it.

Light on the road helps more than any setting: street lamps, or an infrared lamp and a camera without
infrared filter.
