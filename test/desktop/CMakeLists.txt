add_executable(test_traffic test_traffic.cpp)
target_link_libraries(test_traffic PRIVATE TinyTrafficCounter)
if(MSVC)
    target_compile_options(test_traffic PRIVATE /W4)
else()
    target_compile_options(test_traffic PRIVATE -Wall -Wextra)
endif()
if(TINYTRAFFIC_SANITIZE)
    target_compile_options(test_traffic PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(test_traffic PRIVATE -fsanitize=address,undefined)
endif()

# One ctest entry per test case, so that "ctest -j" runs them in parallel.
set(TINYTRAFFIC_TESTS
    EmptyRoad
    SpeedsAndColors
    OppositeVehiclesOverlap
    Column
    Truck
    StopAtLine
    TurnAround
    CrossesTwice
    SmallObjects
    SwayingBranch
    Exposure
    VehicleWhileLearning
    RegionOfInterest
    RandomTraffic
    NightEmptyRoad
    NightStreetLamps
    NightHeadlights
    NightOppositeVehicles
    NightColumn
    AdaptiveThreshold
    LowContrast
    StrongNoise
    NightDetection
    NightModeSetting
    NightLampsOnly
    NightCloseColumn
    NightWeakReflection
    NightParkedLights
    DuskToUnlit
    Dusk
    StreetLampsSwitchedOn
    Callback
    Allocator
    InvalidInput
    PixelFormats
    ByteOrderDetection
    Camera
)
foreach(name ${TINYTRAFFIC_TESTS})
    add_test(NAME ${name} COMMAND test_traffic ${name})
endforeach()
