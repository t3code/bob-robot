// Gesten sind Daten: Schlüsselbilder mit Zeit, acht Winkeln, Augen und Blick. Quelle: sim/gestures.json.
#pragma once
#include <cstdint>

#include "expressions.h"
#include "motion.h"

namespace brain {

struct GestureKey {
  uint16_t endMs;
  int16_t angleCentiDeg[2 * motion::kLegCount];  // LF.hip, LF.lift, RF.hip, ...
  bool linear;
  eyes::Expression expression;
  int8_t lookLeftPercent, lookUpPercent;  // aus Sicht des Roboters
};

struct Gesture {
  const char* id;
  const char* title;  // UTF-8, für Anzeigen
  const GestureKey* keys;
  int keyCount;
};

extern const Gesture kGestures[];
extern const int kGestureCount;

int gestureIndex(const char* id);  // -1: unbekannt
float gestureDurationS(const Gesture& gesture);
motion::Pose gesturePose(const Gesture& gesture, float tS);  // beginnt und endet im Stand
const GestureKey& gestureKeyAt(const Gesture& gesture, float tS);

}  // namespace brain
