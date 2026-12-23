// Tests TinyTrafficCounter with a simulated road and with TinyCamera's
// deterministic test pattern; no webcam is needed.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <random>
#include <vector>

#include "TinyTrafficCounter.h"

using namespace tiny_traffic;

static int failures = 0;

#define CHECK_EQ(actual, expected)                                          \
  do {                                                                      \
    long a = (long)(actual), e = (long)(expected);                          \
    if (a != e) {                                                           \
      fprintf(stderr, "%s:%d: %s: %s is %ld, expected %ld\n", __FILE__,     \
              __LINE__, __func__, #actual, a, e);                           \
      failures++;                                                           \
    }                                                                       \
  } while (0)
#define CHECK(condition) CHECK_EQ(!!(condition), 1)

struct Vehicle {
  float x;  // left edge in pixels
  int y, width, height;
  float speed;  // pixels per frame, negative: to the left
  int color;
  bool windows = true;
};

/// The light on the road.
struct Scene {
  int background = 150;  // houses and sky; every second one is brighter
  int road = 100;
  int noise = 5;            // standard deviation; high gain at night
  int beam = 140;           // brightness of the light on the road
  bool headlights = false;  // vehicles have lights and are not lit themselves
};

static const Scene kDay;
/// Street lamps: the vehicles are visible, but there is little contrast.
static const Scene kStreetLamps = {20, 45, 8, 0, false};
/// No other light than that of the vehicles.
static const Scene kUnlit = {4, 8, 6, 140, true};

/// A gray 160x120 picture of a road with moving vehicles and sensor noise.
class Road {
 public:
  static constexpr int kWidth = 160;
  static constexpr int kHeight = 120;

  std::vector<Vehicle> vehicles;
  int exposure = 0;

  Scene scene;

  explicit Road(TrafficConfig config = TrafficConfig(), Scene light = kDay)
      : scene(light), counter(config) {
    CHECK(counter.begin());
    run(config.warmupFrames + 5);
    CHECK(!counter.isLearning());
  }

  void setNoise(int value) {
    scene.noise = value;
    noise = makeNoise();
  }

  void run(int frames) {
    for (int i = 0; i < frames; i++) {
      draw();
      CHECK(counter.process(pixels.data(), pixels.size(), kWidth, kHeight,
                            PIXFORMAT_GRAYSCALE));
      for (Vehicle &v : vehicles) v.x += v.speed;
    }
  }

  void expect(int line, uint32_t leftToRight, uint32_t rightToLeft) {
    if (counter.leftToRight() == leftToRight &&
        counter.rightToLeft() == rightToLeft) {
      return;
    }
    fprintf(stderr, "line %d: counted %u/%u, expected %u/%u\n", line,
            (unsigned)counter.leftToRight(), (unsigned)counter.rightToLeft(),
            (unsigned)leftToRight, (unsigned)rightToLeft);
    failures++;
  }

  TinyTrafficCounter counter;
  std::vector<uint8_t> pixels = std::vector<uint8_t>(kWidth * kHeight);

 private:
  std::mt19937 random{1};
  std::vector<int8_t> noise = makeNoise();

  /// Precalculated, because a new value for every pixel would be slow.
  std::vector<int8_t> makeNoise() {
    std::normal_distribution<float> distribution(0, (float)scene.noise);
    std::vector<int8_t> result(2 * kWidth * kHeight);
    for (int8_t &value : result) value = (int8_t)distribution(random);
    return result;
  }

  /// Light of the headlight, its beam on the road, and the tail light.
  int lightOf(const Vehicle &v, int x, int y) const {
    const int left = (int)v.x, right = left + v.width - 1;
    const int front = v.speed > 0 ? right : left;
    const int rear = v.speed > 0 ? left : right;
    const int dy = y - (v.y + v.height * 2 / 3);
    if (abs(x - front) <= 3 && abs(dy) <= 3) return 255;
    if (abs(x - rear) <= 2 && abs(dy) <= 2) return 140;
    const int ahead = v.speed > 0 ? x - front : front - x;
    const int length = 40;
    if (ahead > 0 && ahead < length && dy >= 0 && dy <= 4 + ahead / 5) {
      return scene.beam * (length - ahead) / length;
    }
    return 0;
  }

  void draw() {
    const int8_t *frameNoise = &noise[random() % (kWidth * kHeight)];
    for (int y = 0; y < kHeight; y++) {
      for (int x = 0; x < kWidth; x++) {
        int value = y < 40 ? scene.background * (x / 20 % 2 ? 6 : 5) / 5 : scene.road;
        int light = 0;
        for (const Vehicle &v : vehicles) {
          if (scene.headlights) light = std::max(light, lightOf(v, x, y));
          int vx = x - (int)v.x, vy = y - v.y;
          if (vx < 0 || vy < 0 || vx >= v.width || vy >= v.height) continue;
          value = v.color;
          // The side windows look exactly like the road.
          bool window = vy > 2 && vy < v.height / 2 && vx > v.width / 5 &&
                        vx < v.width * 4 / 5;
          if (v.windows && window) value = scene.road;
        }
        value = std::max(value, light) + exposure + *frameNoise++;
        pixels[y * kWidth + x] =
            (uint8_t)(value < 0 ? 0 : (value > 255 ? 255 : value));
      }
    }
  }
};

static void testEmptyRoad() {
  Road road;
  road.run(500);
  road.expect(__LINE__, 0, 0);
  CHECK_EQ(road.counter.tracker().trackCount(), 0);
}

static void testSpeedsAndColors() {
  for (int color : {20, 60, 150, 240}) {
    for (float speed : {0.7f, 2.0f, 5.0f, 12.0f, 20.0f}) {
      Road road;
      road.vehicles = {{-40, 60, 40, 24, speed, color}};
      road.run((int)(240 / speed));
      road.expect(__LINE__, 1, 0);
      road.vehicles = {{160, 60, 40, 24, -speed, color}};
      road.run((int)(240 / speed));
      road.expect(__LINE__, 1, 1);
    }
  }
}

static void testOppositeVehiclesOverlap() {
  // Meet at different places and with different speeds.
  for (float speed : {2.0f, 3.5f, 6.0f}) {
    for (int delay = 0; delay <= 80; delay += 10) {
      Road road;
      road.vehicles = {{-40, 66, 40, 24, 4, 30},
                       {160.0f + delay, 54, 36, 22, -speed, 220}};
      road.run(160);
      road.expect(__LINE__, 1, 1);
    }
  }
}

static void testColumn() {
  Road road;
  for (int i = 0; i < 6; i++) {
    road.vehicles.push_back({-40.0f - i * 60, 60, 40, 24, 5, 30 + i * 8});
  }
  road.run(150);
  road.expect(__LINE__, 6, 0);
}

static void testTruck() {
  // Longer than the picture, with uniform sides.
  Road road;
  road.vehicles = {{-200, 40, 200, 60, 6, 220, false}};
  road.run(80);
  road.expect(__LINE__, 1, 0);
  road.vehicles = {{160, 40, 200, 60, -6, 30, false}};
  road.run(80);
  road.expect(__LINE__, 1, 1);
}

static void testStopAtLine() {
  // Waits in the middle of the picture, then drives on: still one vehicle.
  Road road;
  road.vehicles = {{-40, 60, 40, 24, 4, 30}};
  road.run(27);
  road.vehicles[0].speed = 0;
  road.run(60);
  road.vehicles[0].speed = 4;
  road.run(60);
  road.expect(__LINE__, 1, 0);
}

static void testTurnAround() {
  // Leaves on the side on which it came, without reaching the line.
  Road road;
  road.vehicles = {{-40, 60, 40, 24, 3, 30}};
  road.run(20);
  road.vehicles[0].speed = -3;
  road.run(40);
  road.expect(__LINE__, 0, 0);
}

static void testCrossesTwice() {
  // Drives through, turns and comes back: one crossing in each direction.
  Road road;
  road.vehicles = {{-40, 60, 40, 24, 4, 30}};
  road.run(32);
  road.expect(__LINE__, 1, 0);
  road.vehicles[0].speed = -4;
  road.run(40);
  road.expect(__LINE__, 1, 1);
}

static void testSmallObjects() {
  TrafficConfig config;
  config.minVehicleWidth = 15;
  Road road(config);
  road.vehicles = {{-10, 60, 10, 30, 2, 30, false}};  // pedestrian
  road.run(100);
  road.expect(__LINE__, 0, 0);
  road.vehicles = {{-40, 60, 40, 24, 4, 30}};
  road.run(60);
  road.expect(__LINE__, 1, 0);
}

static void testSwayingBranch() {
  Road road;
  road.vehicles = {{70, 10, 24, 20, 2, 40, false}};
  for (int i = 0; i < 100; i++) {
    road.run(4);
    road.vehicles[0].speed = -road.vehicles[0].speed;
  }
  road.expect(__LINE__, 0, 0);
}

static void testExposure() {
  // A sudden change while a vehicle is passing, then a slow one.
  Road road;
  road.vehicles = {{-40, 60, 40, 24, 4, 30}};
  road.run(15);
  road.exposure = 45;
  road.run(50);
  road.expect(__LINE__, 1, 0);
  for (int i = 0; i < 90; i++) {
    road.exposure--;
    road.run(1);
  }
  road.vehicles = {{160, 60, 40, 24, -4, 200}};
  road.run(60);
  road.expect(__LINE__, 1, 1);
}

static void testVehicleWhileLearning() {
  // The background contains a vehicle that then drives away.
  Road road;
  road.vehicles = {{60, 60, 40, 24, 0, 30}};
  road.counter.relearn();
  CHECK(road.counter.isLearning());
  road.run(40);
  road.vehicles[0].speed = 4;
  road.run(300);
  uint32_t before = road.counter.total();
  CHECK(before <= 1);
  road.vehicles = {{160, 60, 40, 24, -4, 30}};
  road.run(60);
  CHECK_EQ(road.counter.total(), before + 1);
}

static void testRegionOfInterest() {
  // Only the lower half is analysed.
  TrafficConfig config;
  config.roiTop = 50;
  Road road(config);
  road.vehicles = {{-40, 10, 40, 24, 4, 30}, {160, 80, 40, 24, -4, 30}};
  road.run(60);
  road.expect(__LINE__, 0, 1);
}

static void testRandomTraffic() {
  // Two lanes, one per direction, whose vehicles partly hide each other.
  Road road;
  std::mt19937 random(7);
  auto between = [&](int low, int high) {
    return low + (int)(random() % (unsigned)(high - low + 1));
  };
  uint32_t expected[2] = {0, 0};
  int wait[2] = {0, 20};
  for (int frame = 0; frame < 6000; frame++) {
    for (int lane = 0; lane < 2; lane++) {
      if (--wait[lane] > 0 || frame > 5800) continue;
      wait[lane] = between(30, 150);
      expected[lane]++;
      int width = between(30, 60);
      int color = random() % 2 ? between(10, 65) : between(135, 250);
      // One speed per lane: vehicles do not drive through each other.
      road.vehicles.insert(
          lane == 0 ? road.vehicles.end() : road.vehicles.begin(),
          {lane == 0 ? -(float)width : 160.0f, lane == 0 ? 72 : 52, width,
           between(20, 28), lane == 0 ? 4.0f : -5.0f, color});
    }
    road.run(1);
    for (size_t i = road.vehicles.size(); i-- > 0;) {
      const Vehicle &v = road.vehicles[i];
      if (v.x < -100 || v.x > 200) {
        road.vehicles.erase(road.vehicles.begin() + (long)i);
      }
    }
  }
  printf("random traffic: counted %u/%u, actual %u/%u\n",
         (unsigned)road.counter.leftToRight(),
         (unsigned)road.counter.rightToLeft(), (unsigned)expected[0],
         (unsigned)expected[1]);
  for (int lane = 0; lane < 2; lane++) {
    long counted = lane == 0 ? road.counter.leftToRight()
                             : road.counter.rightToLeft();
    CHECK(labs(counted - (long)expected[lane]) * 100 <= expected[lane] * 5);
  }
}

static void testNightEmptyRoad() {
  for (const Scene &scene : {kStreetLamps, kUnlit}) {
    Road road(TrafficConfig(), scene);
    road.run(500);
    road.expect(__LINE__, 0, 0);
  }
}

static void testNightStreetLamps() {
  for (int color : {10, 90, 160}) {
    for (float speed : {2.0f, 5.0f, 12.0f}) {
      Road road(TrafficConfig(), kStreetLamps);
      road.vehicles = {{-40, 60, 40, 24, speed, color}};
      road.run((int)(240 / speed));
      road.expect(__LINE__, 1, 0);
      road.vehicles = {{160, 60, 40, 24, -speed, color}};
      road.run((int)(240 / speed));
      road.expect(__LINE__, 1, 1);
    }
  }
}

static void testNightHeadlights() {
  // Headlight, beam and tail light belong to one vehicle.
  for (int width : {30, 40, 60}) {
    for (float speed : {2.0f, 5.0f, 12.0f}) {
      Road road(TrafficConfig(), kUnlit);
      road.vehicles = {{-100, 60, width, 24, speed, 10}};
      road.run((int)(320 / speed));
      road.expect(__LINE__, 1, 0);
      road.vehicles = {{200, 60, width, 24, -speed, 10}};
      road.run((int)(320 / speed));
      road.expect(__LINE__, 1, 1);
    }
  }
}

static void testNightOppositeVehicles() {
  for (int delay = 0; delay <= 80; delay += 20) {
    Road road(TrafficConfig(), kUnlit);
    road.vehicles = {{-100, 76, 40, 24, 4, 10},
                     {200.0f + delay, 44, 40, 24, -4, 10}};
    road.run(100);
    road.expect(__LINE__, 1, 1);
  }
}

static void testNightColumn() {
  Road road(TrafficConfig(), kUnlit);
  for (int i = 0; i < 4; i++) {
    road.vehicles.push_back({-100.0f - i * 110, 60, 40, 24, 5, 10});
  }
  road.run(140);
  road.expect(__LINE__, 4, 0);
}

static void testAdaptiveThreshold() {
  // The threshold follows the noise in both directions, within the limits.
  Scene scene = kDay;
  scene.noise = 1;
  Road road(TrafficConfig(), scene);
  auto average = [&] {
    int sum = 0;
    for (int x = 0; x < 80; x++) sum += road.counter.motion().threshold(x, 50);
    return sum / 80;
  };
  CHECK_EQ(average(), 10);
  road.setNoise(12);  // e.g. a higher gain
  road.run(400);
  CHECK(average() >= 18 && average() <= 32);
  road.setNoise(1);
  road.run(200);
  CHECK_EQ(average(), 10);
  road.expect(__LINE__, 0, 0);
}

static void testLowContrast() {
  // Only 14 brighter or darker than the road.
  Scene scene = kDay;
  scene.noise = 3;
  for (int color : {86, 114}) {
    Road road(TrafficConfig(), scene);
    road.vehicles = {{-40, 60, 40, 24, 4, color}};
    road.run(60);
    road.expect(__LINE__, 1, 0);
  }
}

static void testStrongNoise() {
  Scene scene = kStreetLamps;
  scene.noise = 16;
  Road road(TrafficConfig(), scene);
  road.run(400);
  road.expect(__LINE__, 0, 0);
  road.vehicles = {{-40, 60, 40, 24, 4, 140}};
  road.run(60);
  road.expect(__LINE__, 1, 0);
}

static void testNightDetection() {
  Road day;
  CHECK(!day.counter.isNight());
  Road lamps(TrafficConfig(), kStreetLamps);  // the vehicles are visible
  CHECK(!lamps.counter.isNight());
  Road night(TrafficConfig(), kUnlit);
  CHECK(night.counter.isNight());
  // Vehicles with bright lights do not make it day.
  for (int i = 0; i < 4; i++) {
    night.vehicles.push_back({-100.0f - i * 110, 60, 40, 24, 5, 10});
  }
  for (int i = 0; i < 140; i++) {
    night.run(1);
    CHECK(night.counter.isNight());
  }
  // Around the limit of 25 the mode changes only once.
  Scene dim = {25, 25, 2, 0, false};
  Road road(TrafficConfig(), dim);
  int changes = 0;
  bool last = road.counter.isNight();
  for (int i = 0; i < 300; i++) {
    road.exposure = i / 20 % 2 ? 4 : -8;
    road.run(1);
    if (road.counter.isNight() != last) changes++;
    last = road.counter.isNight();
  }
  CHECK(changes <= 1);
  CHECK(last);
  // Dawn.
  road.exposure = 60;
  road.run(200);
  CHECK(!road.counter.isNight());
}

static void testNightModeSetting() {
  TrafficConfig config;
  config.nightMode = NightMode::On;
  CHECK(Road(config).counter.isNight());
  config.nightMode = NightMode::Off;
  CHECK(!Road(config, kUnlit).counter.isNight());
}

static void testNightLampsOnly() {
  // No visible beam: the headlight and the tail light are separate, small
  // lights, but there is only one vehicle.
  Scene scene = kUnlit;
  scene.beam = 0;
  for (float speed : {2.0f, 5.0f, 9.0f}) {
    Road road(TrafficConfig(), scene);
    road.vehicles = {{-60, 60, 40, 24, speed, 10}};
    road.run((int)(280 / speed));
    road.expect(__LINE__, 1, 0);
    road.vehicles = {{180, 60, 40, 24, -speed, 10}};
    road.run((int)(280 / speed));
    road.expect(__LINE__, 1, 1);
  }
}

static void testNightCloseColumn() {
  // Less than one vehicle length between the vehicles.
  Scene scene = kUnlit;
  for (int beam : {0, 140}) {
    scene.beam = beam;
    Road road(TrafficConfig(), scene);
    for (int i = 0; i < 5; i++) {
      road.vehicles.push_back({-60.0f - i * 72, 60, 40, 24, 5, 10});
    }
    road.run(130);
    road.expect(__LINE__, 5, 0);
  }
}

static void testNightWeakReflection() {
  // The light of a vehicle outside of the picture moves over the road.
  Scene scene = kUnlit;
  scene.headlights = false;
  Road road(TrafficConfig(), scene);
  CHECK(road.counter.isNight());
  road.vehicles = {{-60, 50, 60, 40, 4, 50, false}};
  road.run(70);
  road.expect(__LINE__, 0, 0);
}

static void testNightParkedLights() {
  // A waiting vehicle with its lights on; another one passes on the other lane.
  Road road(TrafficConfig(), kUnlit);
  road.vehicles = {{20, 80, 40, 24, 0.001f, 10}};
  road.run(300);
  road.expect(__LINE__, 0, 0);
  road.vehicles.push_back({180, 30, 40, 24, -5, 10});
  road.run(60);
  road.expect(__LINE__, 0, 1);
}

static void testDuskToUnlit() {
  // The vehicles switch their lights on halfway; then it gets completely dark.
  Road road;
  const int steps = 14;
  for (int i = 1; i <= steps; i++) {
    for (int frame = 0; frame < 80; frame++) {
      float day = 1 - (i - 1 + frame / 80.0f) / steps;
      road.scene.background = (int)(kUnlit.background + day * 146);
      road.scene.road = (int)(kUnlit.road + day * 92);
      road.scene.headlights = i > steps / 2;
      int color = (int)(10 + day * 170);  // the vehicle gets dark as well
      if (frame == 0) road.vehicles = {{-60, 60, 40, 24, 4, color}};
      road.run(1);
    }
    road.expect(__LINE__, (uint32_t)i, 0);
  }
  CHECK(road.counter.isNight());
}

static void testDusk() {
  // From day to night with traffic all the time.
  Road road;
  const int steps = 12;
  for (int i = 1; i <= steps; i++) {
    for (int frame = 0; frame < 60; frame++) {
      float day = 1 - (i - 1 + frame / 60.0f) / steps;
      road.scene.background =
          (int)(kStreetLamps.background +
                day * (kDay.background - kStreetLamps.background));
      road.scene.road =
          (int)(kStreetLamps.road + day * (kDay.road - kStreetLamps.road));
      if (frame == 0) road.vehicles = {{-40, 60, 40, 24, 4, 180}};
      road.run(1);
    }
    road.expect(__LINE__, (uint32_t)i, 0);
  }
}

static void testStreetLampsSwitchedOn() {
  // The road is learned again; after that, vehicles are counted as before.
  Road road(TrafficConfig(), {4, 8, 6, 0, false});
  road.scene = kStreetLamps;
  road.run(100);
  CHECK(!road.counter.isLearning());
  road.expect(__LINE__, 0, 0);
  road.vehicles = {{-40, 60, 40, 24, 4, 120}};
  road.run(60);
  road.expect(__LINE__, 1, 0);
}

static void testCallback() {
  Road road;
  std::vector<TrafficEvent> events;
  road.counter.setCallback(
      [](const TrafficEvent &event, void *context) {
        static_cast<std::vector<TrafficEvent> *>(context)->push_back(event);
      },
      &events);
  road.vehicles = {{160, 60, 40, 24, -8, 30}};
  road.run(40);
  CHECK_EQ(events.size(), 1);
  if (events.size() == 1) {
    CHECK(events[0].direction == TrafficDirection::RightToLeft);
    CHECK(events[0].speed > 4 && events[0].speed < 6);  // 8 of 160 pixels: 5 %
    CHECK(events[0].box.width() >= 18 && events[0].box.width() <= 22);
  }
  road.counter.reset();
  road.expect(__LINE__, 0, 0);
}

static int allocated = 0;
static int allocations = 0;
static int allocationLimit = 0;

static void *countingAllocate(size_t size) {
  if (allocations >= allocationLimit) return nullptr;
  allocations++;
  allocated++;
  return malloc(size);
}

static void countingRelease(void *data) {
  allocated--;
  free(data);
}

static void testAllocator() {
  TrafficConfig config;
  config.allocate = countingAllocate;
  config.release = countingRelease;
  allocationLimit = 1000;
  {
    Road road(config);
    const int blocks = allocated;
    CHECK(blocks > 0);
    road.vehicles = {{-40, 60, 40, 24, 4, 30}};
    road.run(60);
    road.expect(__LINE__, 1, 0);
    CHECK_EQ(allocations, blocks);  // nothing is allocated while it runs
    // Memory is released by the function that belongs to it.
    road.counter.config().allocate = malloc;
    road.counter.config().release = free;
    CHECK(road.counter.begin());
    CHECK_EQ(allocated, 0);
  }
  // Not enough memory: fails at each of the blocks, without a leak.
  const int blocks = allocations;
  for (int limit = 0; limit <= blocks; limit++) {
    allocations = 0;
    allocationLimit = limit;
    TinyTrafficCounter counter(config);
    CHECK_EQ(counter.begin(), limit == blocks);
    counter.end();
    CHECK_EQ(allocated, 0);
  }
  config.allocate = nullptr;
  CHECK(!TinyTrafficCounter(config).begin());
}

static void testInvalidInput() {
  TinyTrafficCounter counter;
  std::vector<uint8_t> data(160 * 120);
  auto process = [&](size_t size, pixformat_t format) {
    return counter.process(data.data(), size, 160, 120, format);
  };
  CHECK(!process(data.size(), PIXFORMAT_GRAYSCALE));  // begin() is missing
  CHECK(!counter.update());
  CHECK(counter.begin());
  CHECK(process(data.size(), PIXFORMAT_GRAYSCALE));
  CHECK(!process(data.size() - 1, PIXFORMAT_GRAYSCALE));
  CHECK(!process(data.size(), PIXFORMAT_RGB565));
  CHECK(!process(data.size(), PIXFORMAT_JPEG));
  CHECK(!counter.process(nullptr, 0, 0, 0, PIXFORMAT_GRAYSCALE));

  TrafficConfig config;
  config.roiLeft = 100;
  CHECK(!TinyTrafficCounter(config).begin());
  camera_config_t camera = TinyTrafficCounter::defaultCameraConfig();
  camera.pixel_format = PIXFORMAT_JPEG;
  CHECK(!counter.begin(camera));
}

static void testPixelFormats() {
  // The same color must give nearly the same brightness in every format.
  const int red = 200, green = 120, blue = 40, expected = 120;
  const uint16_t rgb565 =
      (uint16_t)((red >> 3) << 11 | (green >> 2) << 5 | blue >> 3);
  const uint8_t high = (uint8_t)(rgb565 >> 8), low = (uint8_t)rgb565;
  struct Case {
    pixformat_t format;
    Rgb565Order order;
    std::vector<uint8_t> pattern;
    size_t bytesPerPixel;
  };
  const Case cases[] = {
      {PIXFORMAT_RGB888, Rgb565Order::Auto, {200, 120, 40}, 3},
      {PIXFORMAT_RGB565, Rgb565Order::Auto, {low, high}, 2},
      {PIXFORMAT_RGB565, Rgb565Order::LittleEndian, {low, high}, 2},
      {PIXFORMAT_RGB565, Rgb565Order::BigEndian, {high, low}, 2},
      {PIXFORMAT_YUV422, Rgb565Order::Auto, {120, 0, 120, 255}, 2},
      {PIXFORMAT_GRAYSCALE, Rgb565Order::Auto, {120}, 1},
  };
  // Also a size that is not a multiple of the grid, and a smaller one.
  const size_t sizes[][2] = {{160, 120}, {333, 217}, {50, 31}, {1, 1}};
  for (const Case &c : cases) {
    for (auto &size : sizes) {
      std::vector<uint8_t> data(size[0] * size[1] * c.bytesPerPixel);
      for (size_t i = 0; i < data.size(); i++) {
        data[i] = c.pattern[i % c.pattern.size()];
      }
      TrafficConfig config;
      config.rgb565Order = c.order;
      TinyTrafficCounter counter(config);
      CHECK(counter.begin());
      CHECK(counter.process(data.data(), data.size(), size[0], size[1],
                            c.format));
      CHECK(abs(counter.motion().gray(0, 0) - expected) <= 4);
      CHECK(abs(counter.motion().gray(79, 59) - expected) <= 4);
    }
  }
}

static void testByteOrderDetection() {
  // The same road as big-endian and as little-endian RGB565.
  for (int big = 0; big <= 1; big++) {
    Road road;
    TinyTrafficCounter counter;
    CHECK(counter.begin());
    std::vector<uint8_t> rgb565(road.pixels.size() * 2);
    auto run = [&](int frames) {
      for (int i = 0; i < frames; i++) {
        road.run(1);
        for (size_t p = 0; p < road.pixels.size(); p++) {
          int gray = road.pixels[p];
          int value = (gray >> 3) << 11 | (gray >> 2) << 5 | gray >> 3;
          rgb565[2 * p + (big ? 0 : 1)] = (uint8_t)(value >> 8);
          rgb565[2 * p + (big ? 1 : 0)] = (uint8_t)value;
        }
        CHECK(counter.process(rgb565.data(), rgb565.size(), Road::kWidth,
                              Road::kHeight, PIXFORMAT_RGB565));
      }
    };
    run(35);
    CHECK(!counter.isLearning());
    CHECK(abs(counter.motion().gray(40, 50) - 100) <= 8);
    road.vehicles = {{-40, 60, 40, 24, 4, 30}};
    run(60);
    CHECK_EQ(counter.leftToRight(), 1);
    CHECK_EQ(counter.total(), 1);
  }
}

static void testCamera() {
  // The test pattern of TinyCamera has a white square that moves to the right.
  for (int mirrored = 0; mirrored <= 1; mirrored++) {
    camera_config_t camera = TinyTrafficCounter::defaultCameraConfig();
    camera.source = CAMERA_SOURCE_TEST_PATTERN;
    camera.test_pattern_fps = 0;
    TinyTrafficCounter counter;
    CHECK(counter.begin(camera));
    sensor_t *sensor = counter.camera().sensor();
    sensor->set_hmirror(sensor, mirrored);
    // It needs 35 frames for each pass.
    for (int i = 0; i < 35 * 21; i++) CHECK(counter.update());
    printf("test pattern%s: %u/%u in 20 passes\n", mirrored ? " mirrored" : "",
           (unsigned)counter.leftToRight(), (unsigned)counter.rightToLeft());
    uint32_t expected = mirrored ? counter.rightToLeft() : counter.leftToRight();
    CHECK(expected >= 19 && expected <= 20);
    CHECK_EQ(counter.total(), expected);
    counter.end();
    CHECK(!counter.update());
  }
}

struct Test {
  const char *name;
  void (*run)();
};

static const Test tests[] = {
    {"EmptyRoad", testEmptyRoad},
    {"SpeedsAndColors", testSpeedsAndColors},
    {"OppositeVehiclesOverlap", testOppositeVehiclesOverlap},
    {"Column", testColumn},
    {"Truck", testTruck},
    {"StopAtLine", testStopAtLine},
    {"TurnAround", testTurnAround},
    {"CrossesTwice", testCrossesTwice},
    {"SmallObjects", testSmallObjects},
    {"SwayingBranch", testSwayingBranch},
    {"Exposure", testExposure},
    {"VehicleWhileLearning", testVehicleWhileLearning},
    {"RegionOfInterest", testRegionOfInterest},
    {"RandomTraffic", testRandomTraffic},
    {"NightEmptyRoad", testNightEmptyRoad},
    {"NightStreetLamps", testNightStreetLamps},
    {"NightHeadlights", testNightHeadlights},
    {"NightOppositeVehicles", testNightOppositeVehicles},
    {"NightColumn", testNightColumn},
    {"AdaptiveThreshold", testAdaptiveThreshold},
    {"LowContrast", testLowContrast},
    {"StrongNoise", testStrongNoise},
    {"NightDetection", testNightDetection},
    {"NightModeSetting", testNightModeSetting},
    {"NightLampsOnly", testNightLampsOnly},
    {"NightCloseColumn", testNightCloseColumn},
    {"NightWeakReflection", testNightWeakReflection},
    {"NightParkedLights", testNightParkedLights},
    {"DuskToUnlit", testDuskToUnlit},
    {"Dusk", testDusk},
    {"StreetLampsSwitchedOn", testStreetLampsSwitchedOn},
    {"Callback", testCallback},
    {"Allocator", testAllocator},
    {"InvalidInput", testInvalidInput},
    {"PixelFormats", testPixelFormats},
    {"ByteOrderDetection", testByteOrderDetection},
    {"Camera", testCamera},
};

/// Runs all tests, or only those named on the command line.
int main(int argc, char **argv) {
  int count = 0;
  for (const Test &test : tests) {
    bool selected = argc < 2;
    for (int i = 1; i < argc; i++) {
      if (strcmp(argv[i], test.name) == 0) selected = true;
    }
    if (!selected) continue;
    test.run();
    count++;
  }
  if (count == 0) {
    fprintf(stderr, "no such test\n");
    return 1;
  }
  if (failures == 0) printf("%d test(s) passed\n", count);
  return failures == 0 ? 0 : 1;
}
