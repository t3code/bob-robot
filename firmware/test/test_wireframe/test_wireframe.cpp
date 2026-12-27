#include <unity.h>

#include <cmath>
#include <vector>

#include "wireframe.h"

void setUp() {}
void tearDown() {}

namespace {

void test_sole_matches_kinematics() {
  for (int leg = 0; leg < motion::kLegCount; ++leg)
    for (float hip : {-12.0f, 0.0f, 20.0f, 36.0f})
      for (float lift : {-2.0f, 24.0f, 40.0f, 65.0f}) {
        const auto want = motion::footPosition(static_cast<motion::Leg>(leg), {hip, lift});
        const auto got = ui::solePoint(static_cast<motion::Leg>(leg), {hip, lift});
        TEST_ASSERT_FLOAT_WITHIN(0.01f, want.xMm, got.x);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, want.yMm, got.y);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, want.zMm, got.z);
      }
}

void test_fits_into_picture() {
  constexpr int kW = 248, kH = 180;
  std::vector<uint16_t> pixels(kW * kH + 2, 0xBEEF);
  ui::Wireframe wire(pixels.data() + 1, kW, kH);
  for (float t = 0; t < 1; t += 0.1f) {
    wire.draw(motion::gait(t, {}), t * 100, {0, 1, 2, 3, 0}, 10 * std::sin(9 * t), 10 * std::cos(7 * t));
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, pixels.front());
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, pixels.back());
    int drawn = 0;
    for (int y = 0; y < kH; ++y)
      for (int x = 0; x < kW; ++x) {
        const bool on = pixels[1 + y * kW + x] != 0;
        drawn += on;
        const bool edge = x == 0 || y == 0 || x == kW - 1 || y == kH - 1;
        TEST_ASSERT_FALSE_MESSAGE(on && edge, "Modell ragt aus dem Bild");
      }
    TEST_ASSERT_TRUE(drawn > 2000);
  }
}

// Beliebige Lage darf nie neben den Puffer schreiben.
void test_any_attitude_stays_in_buffer() {
  constexpr int kW = 248, kH = 180;
  std::vector<uint16_t> pixels(kW * kH + 2, 0xBEEF);
  ui::Wireframe wire(pixels.data() + 1, kW, kH);
  for (float roll = -180; roll <= 180; roll += 30)
    for (float pitch = -90; pitch <= 90; pitch += 30) wire.draw(motion::gait(0.1f, {}), 0, {0, 1, 2, 3, 0}, roll, pitch);
  TEST_ASSERT_EQUAL_HEX16(0xBEEF, pixels.front());
  TEST_ASSERT_EQUAL_HEX16(0xBEEF, pixels.back());
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_sole_matches_kinematics);
  RUN_TEST(test_fits_into_picture);
  RUN_TEST(test_any_attitude_stays_in_buffer);
  return UNITY_END();
}
