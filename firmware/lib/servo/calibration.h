// Kalibrierung je Servo: Pin, Richtung, Nullpunkt, Maßstab. Nur hier werden Winkel zu Mikrosekunden. Reines C++.
#pragma once
#include <array>
#include <cstdint>
#include <string>

#include "motion.h"

namespace servo {

constexpr int kJointCount = 8;  // je Bein Hüfte und Heben, Reihenfolge LF, RF, LR, RR
constexpr const char* kJointNames[kJointCount] = {"lf.hip", "lf.lift", "rf.hip", "rf.lift",
                                                  "lr.hip", "lr.lift", "rr.hip", "rr.lift"};
constexpr float kMinPulseUs = 500, kMaxPulseUs = 2500, kCenterPulseUs = 1500;
constexpr float kDefaultUsPerDeg = 2000.0f / 180.0f;
constexpr float kMinUsPerDeg = 7, kMaxUsPerDeg = 15;
constexpr float kMaxTrimDeg = 30;
// Gelenkwinkel, bei dem der Servohebel in Servomitte aufgesteckt wird: Hüftbügel rechtwinklig zum Rumpf,
// Unterseite und Füße ohne Sohlen flach auf dem Tisch
constexpr float kMountHipOutDeg = 0, kMountLiftDeg = 0;

constexpr bool isHip(int joint) { return joint % 2 == 0; }
constexpr float mountDeg(int joint) { return isHip(joint) ? kMountHipOutDeg : kMountLiftDeg; }
float& jointAngle(motion::Pose& pose, int joint);
float jointAngle(const motion::Pose& pose, int joint);
motion::Pose mountPose();

struct JointCalibration {
  int8_t pin = -1;
  int8_t direction = 1;  // 1 oder -1
  float trimDeg = 0;     // verschiebt den Nullpunkt
  float usPerDeg = kDefaultUsPerDeg;
  bool confirmed = false;
};

struct Calibration {
  std::array<JointCalibration, kJointCount> joints;

  // Leer, wenn alles in Ordnung ist, sonst der Grund auf Deutsch.
  std::string problem() const;
  bool complete() const;  // gültig und jedes Gelenk bestätigt
  float pulseUs(int joint, float angleDeg) const;
  std::string toJson() const;
  static bool fromJson(const char* json, Calibration& out, std::string& error);
};

Calibration defaultCalibration(const int8_t (&pins)[kJointCount]);

// Ändert ein Feld (pin, dir, trim, scale, ok). Bei einem Fehler bleibt alles, wie es war.
bool editCalibration(Calibration& calibration, int joint, const char* field, float value, std::string& error);

}  // namespace servo
