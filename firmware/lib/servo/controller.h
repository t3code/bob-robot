// Freigabe, Rampen und NOT-HALT der acht Servos. Reines C++ ohne Heap, läuft im 50-Hz-Bewegungs-Task.
//
// Einziger Weg vom Sollwinkel zum Servo: Ziel -> limit() -> Rampe -> limit() -> Kalibrierung -> Puls.
#pragma once
#include <array>
#include <cstdint>

#include "calibration.h"
#include "motion.h"

namespace servo {

constexpr float kMaxSpeedDegS = 300;
constexpr float kCalibrationSpeedDegS = 30;
constexpr float kLegStaggerS = 0.06f;  // Beine nacheinander einschalten, sonst bricht die Versorgung ein
constexpr float kIdleOffS = 60;
constexpr float kLiveTrimStepDeg = 5;  // größere Änderungen schalten die Servos ab

enum class Mode : uint8_t { Off, Enabling, Active, Calibration, Estop };
const char* modeName(Mode mode);

using Pulses = std::array<float, kJointCount>;  // in µs, 0 = PWM aus

class Controller {
 public:
  explicit Controller(const Calibration& calibration, const motion::Pose& lastPose);

  // Rückgabe false: im jetzigen Zustand nicht erlaubt.
  // dryRun: alles rechnen, aber keinen Servo bestromen. Geht auch ohne Kalibrierung.
  bool activate(bool dryRun = false);
  bool dryRun() const { return dryRun_; }
  bool setTarget(const motion::Pose& target);
  void off();
  void estop();
  bool clearEstop();
  bool beginCalibration();
  bool calibrationMoveJoint(int joint, float angleDeg);  // bestromt nur dieses eine Gelenk
  bool calibrationAllToMount();                          // alle nacheinander in Servomitte
  bool calibrationMoveAll(float hipOutDeg, float liftDeg);  // alle Beine gleich, langsam
  bool calibrationMoveTo(const motion::Pose& target);
  // Neue Nullpunkte ohne Ruck: Die Servos bleiben stehen, nur ihre Winkel heißen danach anders.
  bool calibrationShiftTrims(const Calibration& calibration);
  void setCalibration(const Calibration& calibration);

  Pulses step(float dtS);

  Mode mode() const { return mode_; }
  const motion::Pose& pose() const { return current_; }
  const Calibration& calibration() const { return calibration_; }
  bool settled() const;

 private:
  void assumeLying();  // stromlos sackt BOB auf den Bauch, von dort geht es beim nächsten Einschalten los
  bool jointEnabled(int joint) const;

  Calibration calibration_;
  motion::Pose current_, target_;
  Mode mode_ = Mode::Off;
  bool dryRun_ = false;
  float modeTimeS_ = 0;
  float idleS_ = 0;
  int calibrationJoint_ = -1;  // -1: keines, kJointCount: alle
};

}  // namespace servo
