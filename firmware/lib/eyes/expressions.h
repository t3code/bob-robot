// Erzeugt von tools/gen_gestures.py aus sim/gestures.json, nicht von Hand ändern.
#pragma once
#include <cstdint>

namespace eyes {

enum class Expression : uint8_t {
  Neutral,
  Happy,
  Delighted,
  Sad,
  Angry,
  Suspicious,
  Surprised,
  Love,
  Tired,
  Sleeping,
  Dizzy,
  Crossed,
  WinkLeft,
  WinkRight,
  Cool,
  Loading,
  BatteryLow,
  Searching,
};
constexpr int kExpressionCount = 18;
constexpr const char* kExpressionNames[kExpressionCount] = {
    "neutral",
    "happy",
    "delighted",
    "sad",
    "angry",
    "suspicious",
    "surprised",
    "love",
    "tired",
    "sleeping",
    "dizzy",
    "crossed",
    "wink_left",
    "wink_right",
    "cool",
    "loading",
    "battery_low",
    "searching",
};

}  // namespace eyes
