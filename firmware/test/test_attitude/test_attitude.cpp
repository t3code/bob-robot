#include <unity.h>

#include <cmath>

#include "attitude.h"

using namespace sense;

void setUp() {}
void tearDown() {}

namespace {

constexpr float kDt = 0.01f;
constexpr float kRad = 0.01745329f;

void test_static_tilt() {
  Attitude roll, pitch;
  for (int i = 0; i < 300; ++i) {
    roll.update({0, std::sin(20 * kRad), std::cos(20 * kRad)}, {}, kDt);
    pitch.update({-std::sin(15 * kRad), 0, std::cos(15 * kRad)}, {}, kDt);
  }
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 20, roll.rollDeg());
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 0, roll.pitchDeg());
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 15, pitch.pitchDeg());
}

// Drehrate und Beschleunigung müssen im Vorzeichen zusammenpassen: ohne Nachlauf bei schneller Drehung.
void test_rotation_without_lag() {
  Attitude a;
  a.update({0, 0, 1}, {}, kDt);
  for (int i = 1; i <= 50; ++i) {
    const float deg = i * 1.0f;
    a.update({0, std::sin(deg * kRad), std::cos(deg * kRad)}, {100, 0, 0}, kDt);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, deg, a.rollDeg());
  }
}

void test_ignores_shaking() {
  Attitude a;
  a.update({0, 0, 1}, {}, kDt);
  for (int i = 0; i < 100; ++i) a.update({3, -2, 0}, {}, kDt);
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 0, a.rollDeg());
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 0, a.pitchDeg());
}

void test_rotate_clockwise() {
  const Vec3f right = rotateClockwise({0, 1, 0.5f}, 90);  // oben wird rechts
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 1, right.x);
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0, right.y);
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.5f, right.z);
  const Vec3f diagonal = rotateClockwise({0, 1, 0}, 45);
  TEST_ASSERT_FLOAT_WITHIN(1e-5f, diagonal.x, diagonal.y);
  TEST_ASSERT_TRUE(diagonal.x > 0);
}

void test_body_attitude() {
  const Vec3f level{0, 0, 1};
  const float s = std::sin(20 * kRad), c = std::cos(20 * kRad);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 20, bodyAttitude({0, s, c}, level).pitchDeg);   // vordere Kante hoch
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -20, bodyAttitude({s, 0, c}, level).rollDeg);   // rechte Kante hoch
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0, bodyAttitude({s, 0, c}, {s, 0, c}).rollDeg);
}

void test_gyro_bias() {
  GyroBias b;
  for (int i = 0; i < 150; ++i) b.correct({-5 + (i % 2) * 0.3f, 0.2f, 0});
  TEST_ASSERT_TRUE(b.known());
  TEST_ASSERT_FLOAT_WITHIN(0.2f, 0, b.correct({-4.85f, 0.2f, 0}).x);
  for (int i = 0; i < 500; ++i) b.correct({60.0f * std::sin(i * 0.1f), 0, 0});  // Bewegung ändert nichts
  for (int i = 0; i < 300; ++i) b.correct({40, 0, 0});                          // gleichmäßige Drehung auch nicht
  TEST_ASSERT_FLOAT_WITHIN(0.2f, 0, b.correct({-4.85f, 0.2f, 0}).x);
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_static_tilt);
  RUN_TEST(test_rotation_without_lag);
  RUN_TEST(test_ignores_shaking);
  RUN_TEST(test_gyro_bias);
  RUN_TEST(test_body_attitude);
  RUN_TEST(test_rotate_clockwise);
  return UNITY_END();
}
