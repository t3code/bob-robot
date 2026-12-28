// Gesten gegen sim/gesture_vectors.json, dazu Ablauf, Abbruch und das passende Gesicht.
#include <ArduinoJson.h>
#include <unity.h>

#include <cmath>
#include <fstream>

#include "board.h"
#include "brain.h"
#include "face.h"

using namespace brain;

void setUp() {}
void tearDown() {}

namespace {

constexpr float kDt = 0.02f;
const sense::Vec3f kUpright{0, 0, 1};

struct Robot {
  servo::Controller controller;
  Brain brain;
  Robot() : controller(calibrated(), motion::powerOff(10)) {
    brain.powerOn(controller, false);
    run(4.5f);
  }
  static servo::Calibration calibrated() {
    auto c = servo::defaultCalibration(board::kDefaultServoPins);
    for (auto& j : c.joints) j.confirmed = true;
    return c;
  }
  void run(float seconds, const Drive* drive = nullptr) {
    for (int i = 0; i < std::lround(seconds / kDt); ++i) {
      if (drive) brain.setDrive(*drive);
      brain.step(controller, kDt, &kUpright);
      controller.step(kDt);
    }
  }
  bool standing() const {
    const motion::Pose stand = motion::bodyPose({});
    for (int j = 0; j < servo::kJointCount; ++j)
      if (std::fabs(servo::jointAngle(stand, j) - servo::jointAngle(controller.pose(), j)) > 0.05f) return false;
    return true;
  }
};

void test_matches_reference() {
  JsonDocument reference;
  std::ifstream file("../sim/gesture_vectors.json");
  TEST_ASSERT_FALSE(deserializeJson(reference, file));
  TEST_ASSERT_EQUAL(kGestureCount, reference["gestures"].size());
  const float stepS = reference["stepS"];
  float worst = 0;
  for (int g = 0; g < kGestureCount; ++g) {
    JsonArray rows = reference["gestures"][kGestures[g].id];
    TEST_ASSERT_TRUE(rows.size() > 10);
    for (size_t i = 0; i < rows.size(); ++i) {
      const motion::Pose p = gesturePose(kGestures[g], i * stepS);
      for (int j = 0; j < servo::kJointCount; ++j) {
        const float expected = rows[i][j];
        worst = std::fmax(worst, std::fabs(expected - servo::jointAngle(p, j)));
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.02f, expected, servo::jointAngle(p, j), kGestures[g].id);
      }
    }
  }
  printf("Größte Abweichung der Gesten: %.4f Grad\n", worst);
}

constexpr float kCharacterFadeS = 1;  // Atmen klingt aus, erst dann beginnt die Geste

void test_every_gesture_plays_and_ends_standing() {
  Robot r;
  r.brain.setStyle({0, motion::kMoodOff, 1, 1});  // Atmen würde die Endpose verwischen
  for (int g = 0; g < kGestureCount; ++g) {
    TEST_ASSERT_TRUE(r.brain.playGesture(g));
    TEST_ASSERT_FALSE(r.brain.playGesture(g));  // läuft schon eine
    r.run(0.1f + kCharacterFadeS);
    TEST_ASSERT_EQUAL(g, r.brain.gesture());
    r.run(gestureDurationS(kGestures[g]) + 0.1f);
    TEST_ASSERT_EQUAL(-1, r.brain.gesture());
    TEST_ASSERT_TRUE_MESSAGE(r.standing(), kGestures[g].id);
  }
}

void test_waits_for_walk_to_end() {
  Robot r;
  const Drive forward{1, 0, 0, 0, 0.5f}, centered{0, 0, 0, 0, 0.5f};
  r.run(2, &forward);
  r.brain.setDrive(centered);
  TEST_ASSERT_TRUE(r.brain.playGesture(0));
  r.run(0.1f, &centered);
  TEST_ASSERT_EQUAL(-1, r.brain.gesture());
  r.run(3, &centered);  // Füße hinsetzen, Charakter ausblenden
  TEST_ASSERT_EQUAL(0, r.brain.gesture());
}

void test_interruptions() {
  Robot r;
  const int wave = gestureIndex("wave");
  const Drive forward{1, 0, 0, 0, 0}, lean{0, 0, 1, 1, 0};
  r.brain.playGesture(wave);
  r.run(1.5f, &lean);  // Neigen stört eine Geste nicht
  TEST_ASSERT_EQUAL(wave, r.brain.gesture());
  r.run(0.6f, &forward);  // Laufen bricht sie ab
  TEST_ASSERT_EQUAL(-1, r.brain.gesture());
  r.run(0.5f, &forward);
  TEST_ASSERT_TRUE(r.brain.walking());
  r.run(3);
  r.brain.playGesture(wave);
  r.run(1.5f);
  r.brain.powerOff(r.controller);
  r.run(5);
  TEST_ASSERT_TRUE(r.brain.state() == State::Rest && r.controller.mode() == servo::Mode::Off);
  TEST_ASSERT_FALSE(r.brain.playGesture(wave));  // im Liegen nicht
  r.brain.powerOn(r.controller, false);
  r.run(4);
  TEST_ASSERT_FALSE(r.brain.playGesture(-1));
  TEST_ASSERT_FALSE(r.brain.playGesture(999));
  r.brain.playGesture(wave);
  r.run(1.5f);
  r.controller.estop();
  r.run(0.1f);
  TEST_ASSERT_TRUE(r.brain.state() == State::Rest);
  TEST_ASSERT_TRUE(r.brain.gesture() == -1);
}

void test_faces() {
  using E = eyes::Expression;
  FaceInput in;
  TEST_ASSERT_TRUE(faceFor(in).expression == E::Sleeping);
  in.state = State::Active;
  in.stateTimeS = 0.2f;
  TEST_ASSERT_TRUE(faceFor(in).expression == E::WinkLeft);
  in.stateTimeS = 5;
  in.drive.turnLeft = 1;
  TEST_ASSERT_TRUE(faceFor(in).expression == E::Neutral && faceFor(in).gazeX > 0.9f);
  in.chosen = true;
  in.chosenExpression = E::Love;
  TEST_ASSERT_TRUE(faceFor(in).expression == E::Love);
  in.gesture = gestureIndex("pushups");  // Geste geht vor, der Umfaller vor allem anderen
  in.gestureTimeS = 0.5f;
  TEST_ASSERT_TRUE(faceFor(in).expression == E::Angry);
  in.state = State::Fallen;
  TEST_ASSERT_TRUE(faceFor(in).expression == E::Crossed);
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_matches_reference);
  RUN_TEST(test_every_gesture_plays_and_ends_standing);
  RUN_TEST(test_waits_for_walk_to_end);
  RUN_TEST(test_interruptions);
  RUN_TEST(test_faces);
  return UNITY_END();
}
