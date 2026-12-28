// Spielt die Fahrt aus sim/walker_vectors.json Takt für Takt nach und vergleicht jeden Winkel mit dem Python-Vorbild.
#include <ArduinoJson.h>
#include <unity.h>

#include <cmath>
#include <fstream>
#include <limits>
#include <random>

#include "character.h"

using namespace motion;

void setUp() {}
void tearDown() {}

namespace {

constexpr double kDt = 0.02;

WalkParams paramsFrom(JsonArray values) {
  WalkParams p;
  TEST_ASSERT_EQUAL(kWalkParamCount, values.size());
  for (int i = 0; i < kWalkParamCount; ++i) reinterpret_cast<float*>(&p)[i] = values[i];
  return p;
}

void test_matches_reference() {
  std::ifstream file("../sim/walker_vectors.json");
  JsonDocument doc;
  TEST_ASSERT_FALSE(deserializeJson(doc, file));
  Walker walker(paramsFrom(doc["first"]));
  Character character(7);
  int part = -1, tick = 0;
  float worst = 0;
  for (JsonArray row : doc["rows"].as<JsonArray>()) {
    if (row[0].as<int>() != part) {
      part = row[0];
      if (part == 3) walker.change(paramsFrom(doc["second"]));
    }
    JsonArray plan = doc["plan"][part];
    const int mood = moodIndex(plan[3]);
    TEST_ASSERT_TRUE(mood >= 0);
    const Overlay body = character.step(kDt, mood, plan[4], walker);
    const Pose pose = walker.step(kDt, plan[1], plan[2], 0, body);
    for (int i = 0; i < kLegCount; ++i) {
      worst = std::fmax(worst, std::fabs(pose[i].hipOutDeg - row[1 + 2 * i].as<float>()));
      worst = std::fmax(worst, std::fabs(pose[i].liftDeg - row[2 + 2 * i].as<float>()));
    }
    worst = std::fmax(worst, std::fabs(character.gazeLeft() - row[9].as<float>()));
    worst = std::fmax(worst, std::fabs(character.gazeUp() - row[10].as<float>()));
    if (worst > 0.01f) {
      printf("Takt %d, Abschnitt %d, Abweichung %.4f\n", tick, part, worst);
      TEST_FAIL();
    }
    ++tick;
  }
  TEST_ASSERT_TRUE(tick > 900 && walker.standing() && character.quiet());
  printf("%d Takte, größte Abweichung %.6f\n", tick, worst);
}

void test_any_input_stays_in_limits() {
  std::mt19937 rng(3);
  std::uniform_real_distribution<float> wild(-3, 3);
  const float nan = std::numeric_limits<float>::quiet_NaN();
  Walker walker;
  Character character;
  float v = 0, w = 0, raise = 0;
  int mood = 0;
  for (int n = 0; n < 60000; ++n) {
    if (n % 23 == 0) v = wild(rng), w = wild(rng), raise = 12 * wild(rng), mood = static_cast<int>(rng() % 8) - 1;
    if (n % 997 == 0) v = nan;
    const Pose p = walker.step(n % 501 ? kDt : 0.0, v, w, raise, character.step(kDt, mood, wild(rng), walker, n % 700 < 600));
    for (const auto& leg : p) {
      TEST_ASSERT_TRUE(leg.hipOutDeg >= kHipOutMinDeg - 1e-3f && leg.hipOutDeg <= kHipOutMaxDeg + 1e-3f);
      TEST_ASSERT_TRUE(leg.liftDeg >= kLiftMinDeg - 1e-3f && leg.liftDeg <= kLiftMaxDeg + 1e-3f);
    }
    TEST_ASSERT_TRUE(std::isfinite(walker.forward()) && std::isfinite(walker.phase()));
  }
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_matches_reference);
  RUN_TEST(test_any_input_stays_in_limits);
  return UNITY_END();
}
