// Zustandslogik mit echtem Controller. Schreibt die Bewegung nach ../.tmp/brain_trajectory.csv für sim/replay.py.
#include <unity.h>

#include <cmath>
#include <cstdio>

#include "board.h"
#include "brain.h"

using namespace brain;
using servo::Mode;

void setUp() {}
void tearDown() {}

namespace {

constexpr float kDt = 0.02f;
const sense::Vec3f kUpright{0, 0, 1}, kOnSide{0, 1, 0};

servo::Calibration calibrated() {
  auto c = servo::defaultCalibration(board::kDefaultServoPins);
  for (auto& j : c.joints) j.confirmed = true;
  return c;
}

struct Robot {
  servo::Controller controller{calibrated(), motion::powerOff(10)};
  Brain brain;
  FILE* csv = nullptr;
  const char* phase = "";
  float worstStepDeg = 0;

  servo::Pulses run(float seconds, const sense::Vec3f* up = &kUpright, const Drive* drive = nullptr) {
    servo::Pulses pulses{};
    for (int i = 0; i < std::lround(seconds / kDt); ++i) {
      if (drive) brain.setDrive(*drive);
      const motion::Pose before = controller.pose();
      brain.step(controller, kDt, up);
      pulses = controller.step(kDt);
      if (csv) fprintf(csv, "%s", phase);
      for (int j = 0; j < servo::kJointCount; ++j) {
        const float now = servo::jointAngle(controller.pose(), j);
        worstStepDeg = std::fmax(worstStepDeg, std::fabs(now - servo::jointAngle(before, j)));
        if (csv) fprintf(csv, ",%.3f", now);
      }
      if (csv) fprintf(csv, "\n");
    }
    return pulses;
  }
};

void expectState(State want, const Robot& r) { TEST_ASSERT_EQUAL_STRING(stateName(want), stateName(r.brain.state())); }

void test_full_cycle() {
  Robot r;
  r.csv = fopen("../.tmp/brain_trajectory.csv", "w");
  auto phase = [&](const char* name, float seconds, Drive drive) {
    r.phase = name;
    r.run(seconds, &kUpright, &drive);
  };
  TEST_ASSERT_TRUE(r.brain.powerOn(r.controller, false));
  r.phase = "on";
  r.run(4.0f);
  expectState(State::Active, r);
  phase("forward", 6, {1, 0, 0, 0, 0});
  phase("stop", 2, {});
  phase("backward", 6, {-1, 0, 0, 0, 0});
  phase("turn", 6, {0, 1, 0, 0, 0});
  phase("arc", 4, {0.8f, 0.3f, 0, 0, 0});
  phase("reverse", 3, {-1, 0, 0, 0, 0});  // Richtungswechsel ohne Pause
  phase("low", 4, {1, 0, 0, 0, -1});
  phase("high", 4, {1, 0, 0, 0, 1});
  phase("stop", 2, {});
  phase("tilt", 1.5f, {0, 0, 1, 1, 0});
  phase("tilt", 1.5f, {0, 0, -1, -1, 0});
  phase("stop", 1, {});
  TEST_ASSERT_TRUE(r.brain.playGesture(gestureIndex("wave")));
  phase("wave", 4, {});
  TEST_ASSERT_TRUE(r.brain.playGesture(gestureIndex("wave")));
  phase("wave_interrupted", 1.4f, {});
  phase("wave_interrupted", 1.5f, {1, 0, 0, 0, 0});  // loslaufen, während ein Bein oben ist
  phase("off_while_walking", 1, {1, 0, 0, 0, 0});
  r.brain.powerOff(r.controller);
  r.run(4.5f);
  expectState(State::Rest, r);
  TEST_ASSERT_TRUE(r.controller.mode() == Mode::Off);
  if (r.csv) fclose(r.csv);
  TEST_ASSERT_TRUE(r.worstStepDeg <= servo::kMaxSpeedDegS * kDt + 1e-3f);
}

void test_dead_man_stops_walking() {
  Robot r;
  r.brain.powerOn(r.controller, false);
  r.run(4);
  const Drive forward{1, 0, 0, 0, 0};
  r.run(2, &kUpright, &forward);
  TEST_ASSERT_TRUE(r.brain.walking());
  r.run(kDriveTimeoutS + 0.5f);  // keine Pakete mehr
  const motion::Pose a = r.controller.pose();
  r.run(0.3f);
  for (int j = 0; j < servo::kJointCount; ++j)
    TEST_ASSERT_FLOAT_WITHIN(0.01f, servo::jointAngle(a, j), servo::jointAngle(r.controller.pose(), j));
  r.run(2);
  TEST_ASSERT_FALSE(r.brain.walking());
  expectState(State::Active, r);
}

void test_fall_cuts_power_and_needs_command() {
  Robot r;
  r.brain.powerOn(r.controller, false);
  r.run(4);
  r.run(0.2f, &kOnSide);
  r.run(0.2f);  // nur kurz gekippt: kein Sturz
  expectState(State::Active, r);
  const auto pulses = r.run(0.5f, &kOnSide);
  for (float us : pulses) TEST_ASSERT_EQUAL_FLOAT(0, us);
  expectState(State::Fallen, r);
  TEST_ASSERT_FALSE(r.brain.powerOn(r.controller, false));
  r.run(2);
  expectState(State::Rest, r);
  TEST_ASSERT_TRUE(r.controller.mode() == Mode::Off);
  TEST_ASSERT_TRUE(r.brain.powerOn(r.controller, false));
}

void test_estop_interrupts_waking() {
  Robot r;
  r.brain.powerOn(r.controller, false);
  r.run(1);
  r.brain.powerOff(r.controller);  // Ausschalten unterbricht das Aufwachen nicht
  r.run(0.2f);
  expectState(State::Waking, r);
  r.controller.estop();
  for (float us : r.run(0.1f)) TEST_ASSERT_EQUAL_FLOAT(0, us);
  expectState(State::Rest, r);
  TEST_ASSERT_FALSE(r.brain.powerOn(r.controller, false));
}

void test_dry_run_never_drives_servos() {
  Robot r;
  r.controller = servo::Controller(servo::defaultCalibration(board::kDefaultServoPins), motion::powerOff(10));
  TEST_ASSERT_FALSE(r.brain.powerOn(r.controller, false));  // nicht kalibriert
  TEST_ASSERT_TRUE(r.brain.powerOn(r.controller, true));
  const Drive forward{1, 0, 0, 0, 0};
  for (int i = 0; i < 400; ++i)
    for (float us : r.run(kDt, &kUpright, &forward)) TEST_ASSERT_EQUAL_FLOAT(0, us);
  TEST_ASSERT_TRUE(r.brain.walking());
  r.controller.estop();
  r.controller.clearEstop();
  TEST_ASSERT_FALSE(r.controller.dryRun());
}

void test_broken_drive_values() {
  Robot r;
  r.brain.powerOn(r.controller, false);
  r.run(4);
  const Drive bad{NAN, INFINITY, -INFINITY, NAN, 99};
  r.brain.setPeriod(NAN);
  r.brain.setPeriod(0);
  r.run(3, &kUpright, &bad);
  expectState(State::Active, r);
  for (int j = 0; j < servo::kJointCount; ++j) TEST_ASSERT_TRUE(std::isfinite(servo::jointAngle(r.controller.pose(), j)));
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_full_cycle);
  RUN_TEST(test_dead_man_stops_walking);
  RUN_TEST(test_fall_cuts_power_and_needs_command);
  RUN_TEST(test_estop_interrupts_waking);
  RUN_TEST(test_dry_run_never_drives_servos);
  RUN_TEST(test_broken_drive_values);
  return UNITY_END();
}
