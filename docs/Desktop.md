# Desktop build and tests

## Running the tests

The tests need CMake and a C++17 compiler, but no camera:

```
cmake -S . -B build
cmake --build build
ctest --test-dir build -j 4 --output-on-failure
```

| Program | Content |
|---|---|
| `test_traffic` | A simulated road by day, with street lamps and without light, including noise, overlapping vehicles and changes of the exposure |
| `test_image` | Pixel formats, cutting out the vehicles, invalid pictures and errors |
| `test_camera` | The test pattern of TinyCamera |

A single test can be started with e.g. `build/test/desktop/test_traffic RandomTraffic`.

TinyCamera is taken from the folder next to this one if it is there, otherwise it is downloaded. Use
`-DTINYTRAFFIC_USE_TINYCAMERA=OFF` to do without it.

## Options

| Option | Default | Meaning |
|---|---|---|
| `TINYTRAFFIC_BUILD_TESTS` | `ON` | Build the tests |
| `TINYTRAFFIC_BUILD_EXAMPLES` | `OFF` | Build the sketches with the [Arduino Emulator](https://github.com/pschatzmann/Arduino-Emulator); they use the webcam if there is one, otherwise a test pattern |
| `TINYTRAFFIC_USE_TINYCAMERA` | `ON` | Build the test and the sketches that need TinyCamera |
| `TINYTRAFFIC_USE_TINYREDIS` | `ON` | Build the TrafficRedis sketch, if the sketches are built. It needs TinyREDIS and TinyNTP, and uses a Redis server on this computer |
| `TINYTRAFFIC_SANITIZE` | `OFF` | Use AddressSanitizer and UBSan in the tests |

## Using the library in a CMake project

Call `add_subdirectory()` and link the target `TinyTrafficCounter`. It has no dependencies.
