# Desktop build and tests

## Running the tests

The tests need CMake and a C++17 compiler, but no camera:

```
cmake -S . -B build
cmake --build build
ctest --test-dir build -j 4 --output-on-failure
```

TinyCamera is taken from the folder next to this one if it is there, otherwise it is downloaded.

The tests simulate a road by day, with street lamps and without light, including noise, overlapping
vehicles and changes of the exposure. A single test can be started with e.g.
`build/test/desktop/test_traffic RandomTraffic`.

## Options

| Option | Default | Meaning |
|---|---|---|
| `TINYTRAFFIC_BUILD_TESTS` | `ON` | Build the tests |
| `TINYTRAFFIC_BUILD_EXAMPLES` | `OFF` | Build the sketches with the [Arduino Emulator](https://github.com/pschatzmann/Arduino-Emulator); they use the webcam if there is one, otherwise a test pattern |
| `TINYTRAFFIC_SANITIZE` | `OFF` | Use AddressSanitizer and UBSan in the tests |

## Using the library in a CMake project

Call `add_subdirectory()` and link the target `TinyTrafficCounter`.
