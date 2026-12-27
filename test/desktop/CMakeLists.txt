# Adds a test program with one ctest entry per test case, so that "ctest -j" runs
# them in parallel.
function(tinytraffic_test name library)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE ${library})
    if(MSVC)
        target_compile_options(${name} PRIVATE /W4)
    else()
        target_compile_options(${name} PRIVATE -Wall -Wextra)
    endif()
    if(TINYTRAFFIC_SANITIZE)
        target_compile_options(${name} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${name} PRIVATE -fsanitize=address,undefined)
    endif()
    foreach(case ${ARGN})
        add_test(NAME ${case} COMMAND ${name} ${case})
    endforeach()
endfunction()

# Pictures from memory.
tinytraffic_test(test_image TinyTrafficCounter
        Formats
        BrightnessFunction
        VehicleImage
        VehicleImageMargin
        VehicleImageRegion
        VehicleImageOtherSize
        VehicleImageYuv
        VehicleMask
        VehicleInvalid
        Errors
)

# Simulated traffic.
tinytraffic_test(test_traffic TinyTrafficCounter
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
        EventPosition
        Allocator
        PixelFormats
        ByteOrderDetection
)

if(TINYTRAFFIC_USE_TINYCAMERA)
    tinytraffic_test(test_camera TinyTrafficCounter Camera)
    target_link_libraries(test_camera PRIVATE TinyCamera)
endif()
