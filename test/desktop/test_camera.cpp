// Tests TinyTrafficCounter together with TinyCamera, using its deterministic
// test pattern; no webcam is needed.

#include <TinyCamera.h>

#include "TestUtils.h"
#include "TinyTrafficCounter.h"

using namespace tiny_camera;
using namespace tiny_traffic;

static void testCamera() {
  // The test pattern has a white square that moves to the right.
  for (int mirrored = 0; mirrored <= 1; mirrored++) {
    camera_config_t config = TinyCamera::defaultConfig();
    config.pixel_format = PIXFORMAT_RGB565;
    config.frame_size = FRAMESIZE_QQVGA;
    config.source = CAMERA_SOURCE_TEST_PATTERN;
    config.test_pattern_fps = 0;
    TinyCamera camera;
    CHECK(camera.begin(config));
    sensor_t *sensor = camera.sensor();
    sensor->set_hmirror(sensor, mirrored);
    TinyTrafficCounter counter;
    CHECK(counter.begin());
    // It needs 35 frames for each pass.
    for (int i = 0; i < 35 * 21; i++) {
      TinyCameraFrame frame = camera.captureFrame();
      CHECK(counter.process(TrafficImage(frame.data(), frame.width(),
                                         frame.height(),
                                         TrafficPixelFormat::Rgb565, 0,
                                         frame.size())));
    }
    printf("test pattern%s: %u/%u in 20 passes\n", mirrored ? " mirrored" : "",
           (unsigned)counter.leftToRight(), (unsigned)counter.rightToLeft());
    uint32_t expected = mirrored ? counter.rightToLeft() : counter.leftToRight();
    CHECK(expected >= 19 && expected <= 20);
    CHECK_EQ(counter.total(), expected);
  }
}

static const Test tests[] = {
    {"Camera", testCamera},
};

int main(int argc, char **argv) { return runTests(tests, argc, argv); }
