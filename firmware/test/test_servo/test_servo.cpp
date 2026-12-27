#include <unity.h>

#include <cmath>
#include <limits>
#include <random>

#include "board.h"
#include "controller.h"

using namespace servo;

void setUp() {}
void tearDown() {}

namespace {

constexpr float kDt = 0.02f;

Calibration calibrated() {
  Calibration c = defaultCalibration(board::kDefaultServoPins);
  for (int i = 0; i < kJointCount; ++i) {
    c.joints[i].confirmed = true;
    c.joints[i].direction = i % 3 ? 1 : -1;
  }
  return c;
}

motion::Pose rest() { return motion::powerOff(10); }

int enabledCount(const Pulses& p) {
  int n = 0;
  for (float us : p) n += us > 0;
  return n;
}

Controller activeController() {
  Controller c(calibrated(), rest());
  TEST_ASSERT_TRUE(c.activate());
  for (int i = 0; i < 20; ++i) c.step(kDt);
  TEST_ASSERT_EQUAL(static_cast<int>(Mode::Active), static_cast<int>(c.mode()));
  return c;
}

void test_starts_silent_and_needs_calibration() {
  Controller c(defaultCalibration(board::kDefaultServoPins), rest());
  TEST_ASSERT_EQUAL(0, enabledCount(c.step(kDt)));
  TEST_ASSERT_FALSE(c.activate());
  TEST_ASSERT_FALSE(c.setTarget(rest()));
  TEST_ASSERT_EQUAL(0, enabledCount(c.step(kDt)));
}

void test_legs_start_one_after_another() {
  Controller c(calibrated(), rest());
  c.activate();
  float firstOnS[4] = {-1, -1, -1, -1};
  for (int i = 0; i < 20; ++i) {
    const Pulses p = c.step(kDt);
    for (int leg = 0; leg < 4; ++leg) {
      TEST_ASSERT_EQUAL(p[2 * leg] > 0, p[2 * leg + 1] > 0);
      if (p[2 * leg] > 0 && firstOnS[leg] < 0) firstOnS[leg] = i * kDt;
    }
  }
  for (int leg = 1; leg < 4; ++leg) TEST_ASSERT_TRUE(firstOnS[leg] - firstOnS[leg - 1] >= kLegStaggerS - 0.001f);
}

void test_speed_and_limits_with_wild_targets() {
  Controller c = activeController();
  std::mt19937 rng(7);
  std::uniform_real_distribution<float> wild(-300, 300);
  motion::Pose before = c.pose();
  for (int n = 0; n < 50000; ++n) {
    if (n % 5 == 0) {
      motion::Pose t;
      for (auto& leg : t) leg = {wild(rng), wild(rng)};
      if (n % 100 == 0) t[1].liftDeg = std::numeric_limits<float>::quiet_NaN();
      TEST_ASSERT_TRUE(c.setTarget(t));
    }
    const Pulses p = c.step(kDt);
    for (int i = 0; i < kJointCount; ++i) {
      const float deg = jointAngle(c.pose(), i);
      TEST_ASSERT_TRUE(std::fabs(deg - jointAngle(before, i)) <= kMaxSpeedDegS * kDt + 1e-3f);
      TEST_ASSERT_TRUE(isHip(i) ? deg >= -12.001f && deg <= 36.001f : deg >= -2.001f && deg <= 65.001f);
      TEST_ASSERT_TRUE(p[i] >= kMinPulseUs && p[i] <= kMaxPulseUs);
    }
    before = c.pose();
  }
}

void test_long_pause_does_not_jump() {
  Controller c = activeController();
  c.setTarget(motion::bodyPose({}));
  const float before = c.pose()[0].liftDeg;
  c.step(5);
  TEST_ASSERT_TRUE(c.pose()[0].liftDeg - before <= kMaxSpeedDegS * 0.05f + 0.001f);
}

void test_estop_latches() {
  Controller c = activeController();
  c.estop();
  TEST_ASSERT_EQUAL(0, enabledCount(c.step(kDt)));
  c.off();
  TEST_ASSERT_FALSE(c.activate());
  TEST_ASSERT_FALSE(c.beginCalibration());
  TEST_ASSERT_FALSE(c.setTarget(rest()));
  TEST_ASSERT_EQUAL(0, enabledCount(c.step(kDt)));
  TEST_ASSERT_TRUE(c.clearEstop());
  TEST_ASSERT_EQUAL(0, enabledCount(c.step(kDt)));  // Freigeben allein bestromt nichts
  TEST_ASSERT_TRUE(c.activate());
}

void test_calibration_moves_single_joint_slowly() {
  Controller c(defaultCalibration(board::kDefaultServoPins), rest());
  TEST_ASSERT_TRUE(c.beginCalibration());
  TEST_ASSERT_EQUAL(0, enabledCount(c.step(kDt)));
  TEST_ASSERT_TRUE(c.calibrationMoveJoint(3, 200));
  float before = c.pose()[1].liftDeg;
  TEST_ASSERT_FLOAT_WITHIN(0.01f, kMountLiftDeg, before);
  for (int i = 0; i < 200; ++i) {
    const Pulses p = c.step(kDt);
    TEST_ASSERT_EQUAL(1, enabledCount(p));
    TEST_ASSERT_TRUE(p[3] > 0);
    TEST_ASSERT_TRUE(c.pose()[1].liftDeg - before <= kCalibrationSpeedDegS * kDt + 1e-3f);
    before = c.pose()[1].liftDeg;
  }
  TEST_ASSERT_FLOAT_WITHIN(0.01f, motion::kLiftMaxDeg, before);
  TEST_ASSERT_FALSE(c.calibrationMoveJoint(8, 0));
  TEST_ASSERT_FALSE(c.calibrationMoveJoint(0, std::numeric_limits<float>::quiet_NaN()));
}

void test_changing_pin_switches_off() {
  Controller c(defaultCalibration(board::kDefaultServoPins), rest());
  c.beginCalibration();
  c.calibrationAllToMount();
  for (int i = 0; i < 20; ++i) c.step(kDt);
  Pulses p = c.step(kDt);
  TEST_ASSERT_EQUAL(8, enabledCount(p));
  for (float us : p) TEST_ASSERT_FLOAT_WITHIN(0.1f, kCenterPulseUs, us);
  Calibration k = c.calibration();
  k.joints[0].trimDeg = 1;
  c.setCalibration(k);
  TEST_ASSERT_EQUAL(8, enabledCount(c.step(kDt)));
  k.joints[0].pin = 42;
  c.setCalibration(k);
  TEST_ASSERT_EQUAL(0, enabledCount(c.step(kDt)));
}

void test_idle_switches_off_only_when_resting() {
  Controller c = activeController();
  for (int i = 0; i < 49 * 60; ++i) c.step(kDt);
  TEST_ASSERT_EQUAL(static_cast<int>(Mode::Active), static_cast<int>(c.mode()));
  for (int i = 0; i < 2 * 50; ++i) c.step(kDt);
  TEST_ASSERT_EQUAL(static_cast<int>(Mode::Off), static_cast<int>(c.mode()));
  c = activeController();
  c.setTarget(motion::bodyPose({}));
  for (int i = 0; i < 70 * 50; ++i) c.step(kDt);
  TEST_ASSERT_EQUAL(static_cast<int>(Mode::Active), static_cast<int>(c.mode()));  // im Stand nicht fallen lassen
}

void test_validation_and_json() {
  Calibration c = calibrated();
  c.joints[2].trimDeg = -3.5f;
  Calibration back;
  std::string error;
  TEST_ASSERT_TRUE(Calibration::fromJson(c.toJson().c_str(), back, error));
  TEST_ASSERT_TRUE(back.complete());
  TEST_ASSERT_FLOAT_WITHIN(1e-4f, -3.5f, back.joints[2].trimDeg);
  TEST_ASSERT_EQUAL(-1, back.joints[0].direction);

  auto broken = [&](auto change) {
    Calibration k = calibrated();
    change(k);
    TEST_ASSERT_FALSE(k.problem().empty());
    TEST_ASSERT_FALSE(k.complete());
    TEST_ASSERT_FALSE(Calibration::fromJson(k.toJson().c_str(), back, error));
  };
  broken([](auto& k) { k.joints[1].pin = 46; });
  broken([](auto& k) { k.joints[1].pin = k.joints[0].pin; });
  broken([](auto& k) { k.joints[1].direction = 0; });
  broken([](auto& k) { k.joints[1].trimDeg = 45; });
  broken([](auto& k) { k.joints[1].usPerDeg = 0; });
  broken([](auto& k) { k.joints[1].trimDeg = std::numeric_limits<float>::quiet_NaN(); });
  for (const char* bad : {"", "{", "[]", "{\"version\":1}", "{\"version\":9,\"joints\":{}}"})
    TEST_ASSERT_FALSE(Calibration::fromJson(bad, back, error));
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_starts_silent_and_needs_calibration);
  RUN_TEST(test_legs_start_one_after_another);
  RUN_TEST(test_speed_and_limits_with_wild_targets);
  RUN_TEST(test_long_pause_does_not_jump);
  RUN_TEST(test_estop_latches);
  RUN_TEST(test_calibration_moves_single_joint_slowly);
  RUN_TEST(test_changing_pin_switches_off);
  RUN_TEST(test_idle_switches_off_only_when_resting);
  RUN_TEST(test_validation_and_json);
  return UNITY_END();
}
