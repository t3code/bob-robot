#include <unity.h>

#include <cmath>
#include <limits>
#include <random>

#include "board.h"
#include "controller.h"
#include "lift_calibrator.h"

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

void test_calibration_moves_all_within_limits() {
  Controller c(defaultCalibration(board::kDefaultServoPins), rest());
  TEST_ASSERT_FALSE(c.calibrationMoveAll(10, 10));  // nur in der Kalibrierung
  c.beginCalibration();
  TEST_ASSERT_FALSE(c.calibrationMoveAll(std::numeric_limits<float>::quiet_NaN(), 0));
  TEST_ASSERT_TRUE(c.calibrationMoveAll(200, 200));
  TEST_ASSERT_EQUAL(2, enabledCount(c.step(kDt)));  // Bein für Bein
  float before = c.pose()[0].liftDeg;
  for (int i = 0; i < 200; ++i) {
    c.step(kDt);
    TEST_ASSERT_TRUE(c.pose()[0].liftDeg - before <= kCalibrationSpeedDegS * kDt + 1e-3f);
    before = c.pose()[0].liftDeg;
  }
  TEST_ASSERT_TRUE(c.calibrationMoveAll(0, 0));
  TEST_ASSERT_EQUAL(8, enabledCount(c.step(kDt)));  // beim nächsten Ziel setzt keiner aus
  TEST_ASSERT_TRUE(c.calibrationMoveAll(200, 200));
  for (int i = 0; i < 200; ++i) c.step(kDt);
  for (const auto& leg : c.pose()) {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, motion::kHipOutMaxDeg, leg.hipOutDeg);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, motion::kLiftMaxDeg, leg.liftDeg);
  }
  c.estop();
  TEST_ASSERT_FALSE(c.calibrationMoveAll(0, 0));
}

// Ruhelage des Körpers auf dem Tisch: die Ebene unter allen Auflagepunkten, die den Schwerpunkt am tiefsten lässt.
sense::Vec3f restingUp(const std::array<float, 4>& realLiftDeg, float comX, float comY) {
  struct P { float x, y, z; } p[8];
  for (int i = 0; i < 4; ++i) {
    const float sx = i < 2 ? 1 : -1, sy = i % 2 ? -1 : 1;
    p[i] = {31 * sx, 31 * sy, 0};
    p[4 + i] = {37.4f * sx, 109.5f * sy, 0.3f - 48 * std::sin(realLiftDeg[i] / 57.29578f)};
  }
  float best = -1e9f, bestA = 0, bestB = 0;
  for (int i = 0; i < 8; ++i)
    for (int j = i + 1; j < 8; ++j)
      for (int k = j + 1; k < 8; ++k) {
        const float ux = p[j].x - p[i].x, uy = p[j].y - p[i].y, uz = p[j].z - p[i].z;
        const float vx = p[k].x - p[i].x, vy = p[k].y - p[i].y, vz = p[k].z - p[i].z;
        const float det = ux * vy - uy * vx;
        if (std::fabs(det) < 1) continue;
        const float a = (uz * vy - uy * vz) / det, b = (ux * vz - uz * vx) / det;
        const float c = p[i].z - a * p[i].x - b * p[i].y;
        bool below = true;
        for (const P& q : p) below = below && a * q.x + b * q.y + c <= q.z + 1e-3f;
        if (below && a * comX + b * comY + c > best) best = a * comX + b * comY + c, bestA = a, bestB = b;
      }
  const float n = std::sqrt(bestA * bestA + bestB * bestB + 1);
  return {-bestA / n, -bestB / n, 1 / n};
}

// Rückgabe: größter Restfehler der Heber in Grad, -1 wenn abgebrochen
float runAutoLift(std::mt19937& rng, float maxErrorDeg, bool onStand, LiftCalibrator& lift, Controller& c) {
  std::uniform_real_distribution<float> error(-maxErrorDeg, maxErrorDeg), com(-5, 5);
  std::normal_distribution<float> noise(0, 0.0005f);
  std::array<float, 4> trueTrim;
  for (float& t : trueTrim) t = error(rng);
  const float comX = com(rng), comY = com(rng);
  c.beginCalibration();
  c.calibrationAllToMount();
  for (int i = 0; i < 50; ++i) c.step(kDt);
  Pulses pulses = c.step(kDt);
  TEST_ASSERT_TRUE(lift.start(c, true));
  for (int i = 0; i < 6000 && lift.state() == LiftCalibrator::State::Running; ++i) {
    std::array<float, 4> real;
    for (int leg = 0; leg < 4; ++leg) {
      const auto& j = c.calibration().joints[leg * 2 + 1];
      real[leg] = (pulses[leg * 2 + 1] - kCenterPulseUs) / (j.direction * j.usPerDeg) - trueTrim[leg];
      TEST_ASSERT_TRUE(real[leg] > -12 && real[leg] < 25);  // nie an den Anschlag
    }
    sense::Vec3f up = onStand ? sense::Vec3f{0, 0, 1} : restingUp(real, comX, comY);
    up = {up.x + noise(rng), up.y + noise(rng), up.z};
    lift.step(c, kDt, &up);
    const Pulses next = c.step(kDt);
    TEST_ASSERT_EQUAL(8, enabledCount(next));  // kein Servo verliert zwischendurch sein Signal
    for (int j = 0; j < kJointCount; ++j) {  // und keiner bekommt einen Sprung
      TEST_ASSERT_TRUE(std::fabs(next[j] - pulses[j]) <= kCalibrationSpeedDegS * kDt * kDefaultUsPerDeg + 0.1f);
    }
    pulses = next;
  }
  if (lift.state() != LiftCalibrator::State::Done) return -1;
  float worst = 0;
  for (int leg = 0; leg < 4; ++leg) worst = std::max(worst, std::fabs(c.calibration().joints[leg * 2 + 1].trimDeg - trueTrim[leg]));
  return worst;
}

void test_auto_lift_finds_zero() {
  std::mt19937 rng(7);
  float worst = 0;
  for (int run = 0; run < 40; ++run) {
    Controller c(calibrated(), rest());
    LiftCalibrator lift;
    const float error = runAutoLift(rng, 4, false, lift, c);
    if (error < 0) TEST_FAIL_MESSAGE(lift.message());
    worst = std::max(worst, error);
  }
  printf("Heber automatisch: groesster Restfehler %.2f Grad\n", worst);
  TEST_ASSERT_TRUE(worst < 0.6f);
}

void test_auto_lift_gives_up_safely() {
  std::mt19937 rng(7);
  Controller c(calibrated(), rest());
  LiftCalibrator lift;
  TEST_ASSERT_FALSE(lift.start(c, true));  // nur in der Kalibrierung
  TEST_ASSERT_EQUAL_FLOAT(-1, runAutoLift(rng, 3, true, lift, c));  // auf dem Ständer gibt es keinen Boden
  TEST_ASSERT_EQUAL_FLOAT(0, c.calibration().joints[1].trimDeg);  // alte Werte sind zurück
  TEST_ASSERT_FALSE(lift.start(c, false));
  TEST_ASSERT_TRUE(lift.start(c, true));
  c.estop();
  const sense::Vec3f up{0, 0, 1};
  lift.step(c, kDt, &up);
  TEST_ASSERT_TRUE(lift.state() == LiftCalibrator::State::Failed);
  TEST_ASSERT_EQUAL_FLOAT(0, c.calibration().joints[1].trimDeg);
  TEST_ASSERT_EQUAL(0, enabledCount(c.step(kDt)));
}

// Nach NOT-HALT im Stand sackt BOB auf den Bauch. Beim nächsten Einschalten dürfen die Beine nicht in den Stand springen.
void test_restart_after_estop_begins_lying() {
  motion::Pose standing;
  standing.fill({10, 43});
  Controller afterBoot(calibrated(), standing);  // gemerkte Pose aus dem Speicher
  Controller c(calibrated(), rest());
  c.activate();
  for (int i = 0; i < 50; ++i) c.step(kDt);
  c.setTarget(standing);
  for (int i = 0; i < 100; ++i) c.step(kDt);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 43, c.pose()[0].liftDeg);
  c.estop();
  c.clearEstop();
  for (Controller* k : {&c, &afterBoot}) {
    TEST_ASSERT_TRUE(k->activate());
    k->step(kDt);
    for (const auto& leg : k->pose()) {
      TEST_ASSERT_FLOAT_WITHIN(0.01f, motion::kRestLiftDeg, leg.liftDeg);
      TEST_ASSERT_FLOAT_WITHIN(0.01f, 10, leg.hipOutDeg);
    }
  }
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
  RUN_TEST(test_calibration_moves_all_within_limits);
  RUN_TEST(test_auto_lift_finds_zero);
  RUN_TEST(test_auto_lift_gives_up_safely);
  RUN_TEST(test_restart_after_estop_begins_lying);
  RUN_TEST(test_changing_pin_switches_off);
  RUN_TEST(test_idle_switches_off_only_when_resting);
  RUN_TEST(test_validation_and_json);
  return UNITY_END();
}
