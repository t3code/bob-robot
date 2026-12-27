// Maße und Grenzen des Roboters. Quelle: model/kinematics.json und sim/bob_ref.py. Nichts davon schätzen.
#pragma once

namespace motion {

constexpr float kHipXyMm = 31.0f;
constexpr float kHipToKneeMm = 24.0f;
constexpr float kKneeAboveHipMm = 8.8f;
constexpr float kThighMm = 48.0f;
constexpr float kAnkleToSoleMm = 17.0f;
constexpr float kSoleRadialMm = 6.46f;
constexpr float kSoleOutwardMm = 6.4f;
constexpr float kKneeToLowestMm = 14.8f;

// Weiche Grenzen der Firmware
constexpr float kHipOutMinDeg = -12.0f;
constexpr float kHipOutMaxDeg = 36.0f;
constexpr float kLiftMinDeg = -2.0f;
constexpr float kLiftMaxDeg = 65.0f;
constexpr float kPairInwardMaxDeg = 30.0f;  // vorn + hinten derselben Seite zusammen

constexpr float kStandLiftDeg = 40.0f;
constexpr float kRestLiftDeg = 2.0f;
constexpr float kWalkHipCenterDeg = 12.0f;
constexpr float kStrokeDeg = 24.0f;
constexpr float kFootRaiseMm = 7.0f;  // mehr hebt höher, wackelt aber stärker
constexpr float kSwingShare = 0.35f;
constexpr float kPeriodS = 0.9f;

constexpr float kHulaDurationS = 1.6f;
constexpr float kHulaAmplitudeDeg = 6.0f;
constexpr float kPowerOnDurationS = 3.5f;
constexpr float kPowerOffDurationS = 2.2f;

}  // namespace motion
