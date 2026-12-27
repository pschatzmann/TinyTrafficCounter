# Image sources

The library analyses pictures from any source: a camera library, a video file or a network stream. It
depends neither on a camera library nor on Arduino, only on C++11.

All classes are in the namespace `tiny_traffic`. Arduino sketches can use them directly; other programs
need `using namespace tiny_traffic;`.

## TinyCamera

[TinyCamera](https://github.com/pschatzmann/TinyCamera) supports ESP32, RP2040, STM32 and the desktop.
Its default format is JPEG, so select an uncompressed one:

```C++
camera_config_t config = TinyCamera::defaultConfig();
config.pixel_format = PIXFORMAT_RGB565;  // supported on all platforms
config.frame_size = FRAMESIZE_QQVGA;     // 160x120 is enough
setPinsAiThinker(config);                // the preset for your board
camera.begin(config);
```

For each frame:

```C++
TinyCameraFrame frame = camera.captureFrame();
if (frame) {
  counter.process(TrafficImage(frame.data(), frame.width(), frame.height(),
                               TrafficPixelFormat::Rgb565, 0, frame.size()));
}
```

The last parameter makes sure that incomplete frames, or JPEG frames selected by mistake, are rejected.
The [TrafficCounter](../examples/TrafficCounter) example is a complete sketch.

## Pictures in memory

`TrafficImage(data, width, height, format, stride, size)` describes the picture. The data is not copied
and can be reused after `process()`.

| Parameter | Meaning |
|---|---|
| `data` | The first pixel |
| `width`, `height` | Any size, but the same for all pictures. 160x120 is enough for the default grid. |
| `format` | See below |
| `stride` | Optional: bytes from one row to the next, if there is a gap between the rows |
| `size` | Optional: number of available bytes. Incomplete pictures are then rejected. |

| `TrafficPixelFormat` | Bytes per pixel | |
|---|---|---|
| `Grayscale` | 1 | Also for the Y plane of planar formats such as NV12 or I420 |
| `Rgb565` | 2 | The byte order is detected, or set with `rgb565Order` |
| `Yuyv`, `Uyvy` | 2 | YUV 4:2:2 |
| `Rgb888` | 3 | RGB or BGR |
| `Rgba8888` | 4 | RGBA or BGRA |

Compressed pictures such as JPEG must be decoded first. The [CustomImage](../examples/CustomImage) example
uses a picture in memory.

## Any other format

Instead of a `TrafficImage`, you can pass the size and a function that returns the brightness (0-255) of
a pixel:

```C++
counter.process(width, height, [&](size_t x, size_t y) {
  return myPicture.brightness(x, y);
});
```

The function is called for up to 16 pixels per grid cell, which is up to 76800 times per picture with
the default grid, so it should be fast.

[Cutting out the vehicles](Usage.md#picture-and-shape-of-a-vehicle) with `vehicleImage()` needs a
`TrafficImage`; `vehicleMask()` works with any source.

## Requirements

- The pictures must be passed in the right order and at a steady rate, because the background and the
  speeds are measured in frames.
- The camera must not move, see [Camera setup](CameraSetup.md).
