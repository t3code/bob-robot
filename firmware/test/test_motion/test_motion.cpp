// Vergleicht lib/motion mit sim/reference_vectors.json (Toleranz 0,01) und prüft die Grenzen mit beliebigen Eingaben.
#include <ArduinoJson.h>
#include <unity.h>

#include <cmath>
#include <fstream>
#include <limits>
#include <random>

#include "motion.h"

using namespace motion;

namespace {

constexpr float kTolerance = 0.01f;
constexpr const char* kLegNames[kLegCount] = {"LF", "RF", "LR", "RR"};
JsonDocument reference;
float worstDeviation = 0;

void expectNear(float expected, float actual) {
  worstDeviation = std::fmax(worstDeviation, std::fabs(expected - actual));
  TEST_ASSERT_FLOAT_WITHIN(kTolerance, expected, actual);
}

JsonArray section(const char* name, size_t expectedCount) {
  JsonArray a = reference[name].as<JsonArray>();
  TEST_ASSERT_EQUAL_MESSAGE(expectedCount, a.size(), name);
  return a;
}

void expectPose(JsonObject expected, const Pose& actual) {
  for (int i = 0; i < kLegCount; ++i) {
    JsonArray leg = expected[kLegNames[i]].as<JsonArray>();
    TEST_ASSERT_EQUAL(2, leg.size());
    expectNear(leg[0], actual[i].hipOutDeg);
    expectNear(leg[1], actual[i].liftDeg);
  }
}

void expectWithinLimits(const Pose& p) {
  constexpr float kRounding = 1e-4f;
  for (const auto& leg : p) {
    TEST_ASSERT_TRUE(leg.hipOutDeg >= kHipOutMinDeg - kRounding && leg.hipOutDeg <= kHipOutMaxDeg + kRounding);
    TEST_ASSERT_TRUE(leg.liftDeg >= kLiftMinDeg - kRounding && leg.liftDeg <= kLiftMaxDeg + kRounding);
  }
  TEST_ASSERT_TRUE(-(p[LF].hipOutDeg + p[LR].hipOutDeg) <= kPairInwardMaxDeg + kRounding);
  TEST_ASSERT_TRUE(-(p[RF].hipOutDeg + p[RR].hipOutDeg) <= kPairInwardMaxDeg + kRounding);
}

void test_foot() {
  for (JsonObject v : section("foot", 64)) {
    int leg = 0;
    while (leg < kLegCount && v["leg"] != kLegNames[leg]) ++leg;
    TEST_ASSERT_LESS_THAN(kLegCount, leg);
    const Vec3 f = footPosition(static_cast<Leg>(leg), {v["hip"], v["lift"]});
    expectNear(v["xyz"][0], f.xMm);
    expectNear(v["xyz"][1], f.yMm);
    expectNear(v["xyz"][2], f.zMm);
  }
}

void test_gait() {
  for (JsonObject v : section("gait", 85)) {
    GaitParams g;
    g.forward = v["v"];
    g.turnLeft = v["w"];
    expectPose(v["out"], gait(v["t"], g));
  }
}

void test_hula() {
  for (JsonObject v : section("hula", 17)) expectPose(v["out"], hula(v["t"]));
}
void test_power_on() {
  for (JsonObject v : section("power_on", 38)) expectPose(v["out"], powerOn(v["t"]));
}
void test_power_off() {
  for (JsonObject v : section("power_off", 26)) expectPose(v["out"], powerOff(v["t"]));
}

void test_body_pose() {
  for (JsonObject v : section("body_pose", 4)) {
    BodyPose b;
    b.rollDeg = v["roll"];
    b.pitchDeg = v["pitch"];
    b.yawDeg = v["yaw"];
    expectPose(v["out"], bodyPose(b));
  }
}

void test_limits_random_input() {
  std::mt19937 rng(1);
  std::uniform_real_distribution<float> wild(-200, 200);
  for (int n = 0; n < 100000; ++n) {
    Pose p;
    for (auto& leg : p) leg = {wild(rng), wild(rng)};
    expectWithinLimits(limit(p));
    GaitParams g;
    g.forward = wild(rng);
    g.turnLeft = wild(rng);
    g.heightLiftDeg = wild(rng);
    g.strokeDeg = wild(rng);
    expectWithinLimits(gait(wild(rng), g));
    BodyPose b;
    b.heightLiftDeg = wild(rng);
    b.rollDeg = wild(rng);
    b.pitchDeg = wild(rng);
    b.yawDeg = wild(rng);
    b.hipOutDeg = wild(rng);
    expectWithinLimits(bodyPose(b));
  }
}

void test_limits_broken_input() {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();
  for (float bad : {nan, inf, -inf}) {
    Pose p;
    for (auto& leg : p) leg = {bad, bad};
    expectWithinLimits(limit(p));
    GaitParams g;
    g.forward = bad;
    expectWithinLimits(gait(0.1f, g));
    g.forward = 1;
    g.periodS = 0;
    expectWithinLimits(gait(bad, g));
    BodyPose b;
    b.rollDeg = bad;
    expectWithinLimits(bodyPose(b));
  }
}

}  // namespace

void setUp() {}
void tearDown() {}

int main(int, char**) {
  std::ifstream file("../sim/reference_vectors.json");  // PlatformIO startet Tests im Ordner firmware/
  const auto error = deserializeJson(reference, file);
  UNITY_BEGIN();
  if (error) {
    printf("reference_vectors.json: %s\n", error.c_str());
    return 1;
  }
  RUN_TEST(test_foot);
  RUN_TEST(test_gait);
  RUN_TEST(test_hula);
  RUN_TEST(test_power_on);
  RUN_TEST(test_power_off);
  RUN_TEST(test_body_pose);
  RUN_TEST(test_limits_random_input);
  RUN_TEST(test_limits_broken_input);
  printf("Größte Abweichung von der Referenz: %.6f\n", worstDeviation);
  return UNITY_END();
}
