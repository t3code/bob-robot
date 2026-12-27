// Kinematik, Gang und Körperbewegung. Portierung von sim/bob_ref.py, reines C++ ohne Arduino und ohne Heap.
//
// hipOut > 0: Bein schwenkt vom Körper weg. lift > 0: Fuß nach unten, Körper höher. Beine aus Sicht des Roboters.
// Jede Pose, die hier herauskommt, ist bereits durch limit() gelaufen.
#pragma once
#include <array>
#include <cstdint>

#include "geometry.h"

namespace motion {

enum Leg : uint8_t { LF, RF, LR, RR, kLegCount };

struct LegAngles {
  float hipOutDeg = 0;
  float liftDeg = 0;
};

using Pose = std::array<LegAngles, kLegCount>;

struct Vec3 {
  float xMm, yMm, zMm;
};

struct BodyPose {
  float heightLiftDeg = kStandLiftDeg;
  float rollDeg = 0;   // > 0: linke Seite hoch
  float pitchDeg = 0;  // > 0: Nase hoch
  float yawDeg = 0;    // > 0: nach links drehen
  float hipOutDeg = 0;
};

struct GaitParams {
  float forward = 1;   // -1..1
  float turnLeft = 0;  // -1..1
  float heightLiftDeg = kStandLiftDeg;
  float periodS = kPeriodS;
  float strokeDeg = kStrokeDeg;
};

// Weiche Grenzen. Auch NaN und unendliche Werte ergeben eine Pose innerhalb der Grenzen.
Pose limit(const Pose& pose);

Pose blend(const Pose& a, const Pose& b, float u);  // u = 0: a, u = 1: b
Vec3 footPosition(Leg leg, const LegAngles& angles);
float lowestClearanceMm(float liftDeg);
Pose bodyPose(const BodyPose& body);
Pose gait(float tS, const GaitParams& params);
Pose hula(float tS, float durationS = kHulaDurationS, float amplitudeDeg = kHulaAmplitudeDeg,
          float heightLiftDeg = kStandLiftDeg, int turns = 1);
Pose powerOn(float tS);
Pose powerOff(float tS);

}  // namespace motion
