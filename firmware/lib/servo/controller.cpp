#include "controller.h"

#include <algorithm>
#include <cmath>

namespace servo {

const char* modeName(Mode mode) {
  switch (mode) {
    case Mode::Off: return "AUS";
    case Mode::Enabling: return "STARTET";
    case Mode::Active: return "AKTIV";
    case Mode::Calibration: return "KALIBRIERUNG";
    case Mode::Estop: return "NOT-HALT";
  }
  return "?";
}

Controller::Controller(const Calibration& calibration, const motion::Pose& lastPose)
    : calibration_(calibration), current_(motion::limit(lastPose)), target_(current_) {
  assumeLying();
}

void Controller::assumeLying() {
  for (auto& leg : current_) leg.liftDeg = motion::kRestLiftDeg;
  target_ = current_;
}

bool Controller::activate(bool dryRun) {
  if (mode_ != Mode::Off || !(dryRun || calibration_.complete())) return false;
  dryRun_ = dryRun;
  mode_ = Mode::Enabling;
  modeTimeS_ = idleS_ = 0;
  target_ = current_;
  return true;
}

bool Controller::setTarget(const motion::Pose& target) {
  if (mode_ != Mode::Active) return false;
  target_ = motion::limit(target);
  idleS_ = 0;
  return true;
}

void Controller::off() {
  dryRun_ = false;
  if (mode_ == Mode::Estop) return;
  if (mode_ != Mode::Off) assumeLying();
  mode_ = Mode::Off;
  calibrationJoint_ = -1;
}

void Controller::estop() {
  assumeLying();
  mode_ = Mode::Estop;
  dryRun_ = false;
  calibrationJoint_ = -1;
}

bool Controller::clearEstop() {
  if (mode_ != Mode::Estop) return false;
  mode_ = Mode::Off;
  return true;
}

bool Controller::beginCalibration() {
  if (mode_ != Mode::Off) return false;
  mode_ = Mode::Calibration;
  modeTimeS_ = 0;
  calibrationJoint_ = -1;
  current_ = target_ = mountPose();  // Hebel werden in Servomitte aufgesteckt
  return true;
}

bool Controller::calibrationMoveJoint(int joint, float angleDeg) {
  if (mode_ != Mode::Calibration || joint < 0 || joint >= kJointCount || !std::isfinite(angleDeg)) return false;
  if (joint != calibrationJoint_) {
    target_ = current_;
    calibrationJoint_ = joint;
  }
  jointAngle(target_, joint) = angleDeg;
  target_ = motion::limit(target_);
  return true;
}

bool Controller::calibrationAllToMount() {
  if (mode_ != Mode::Calibration) return false;
  calibrationJoint_ = kJointCount;
  modeTimeS_ = 0;
  target_ = mountPose();
  return true;
}

bool Controller::calibrationMoveAll(float hipOutDeg, float liftDeg) {
  if (!std::isfinite(hipOutDeg) || !std::isfinite(liftDeg)) return false;
  motion::Pose pose;
  pose.fill({hipOutDeg, liftDeg});
  return calibrationMoveTo(pose);
}

bool Controller::calibrationMoveTo(const motion::Pose& target) {
  if (mode_ != Mode::Calibration) return false;
  if (calibrationJoint_ != kJointCount) modeTimeS_ = 0;  // sonst laufen schon alle
  calibrationJoint_ = kJointCount;
  target_ = motion::limit(target);
  return true;
}

bool Controller::calibrationShiftTrims(const Calibration& calibration) {
  if (mode_ != Mode::Calibration) return false;
  for (int i = 0; i < kJointCount; ++i)
    jointAngle(current_, i) += calibration_.joints[i].trimDeg - calibration.joints[i].trimDeg;
  calibration_ = calibration;
  current_ = target_ = motion::limit(current_);
  return true;
}

void Controller::setCalibration(const Calibration& calibration) {
  bool smallTrimOnly = true;
  for (int i = 0; i < kJointCount; ++i) {
    const auto &a = calibration_.joints[i], &b = calibration.joints[i];
    if (a.pin != b.pin || a.direction != b.direction || a.usPerDeg != b.usPerDeg ||
        !(std::fabs(a.trimDeg - b.trimDeg) <= kLiveTrimStepDeg))
      smallTrimOnly = false;
  }
  calibration_ = calibration;
  if (smallTrimOnly) return;
  calibrationJoint_ = -1;
  if (mode_ == Mode::Enabling || mode_ == Mode::Active) off();
}

bool Controller::jointEnabled(int joint) const {
  const bool legStarted = modeTimeS_ >= (joint / 2) * kLegStaggerS;
  switch (mode_) {
    case Mode::Active: return true;
    case Mode::Enabling: return legStarted;
    case Mode::Calibration: return calibrationJoint_ == joint || (calibrationJoint_ == kJointCount && legStarted);
    default: return false;
  }
}

bool Controller::settled() const {
  for (int i = 0; i < kJointCount; ++i)
    if (std::fabs(jointAngle(current_, i) - jointAngle(target_, i)) > 0.01f) return false;
  return true;
}

Pulses Controller::step(float dtS) {
  dtS = dtS > 0 ? std::min(dtS, 0.05f) : 0;  // nach einem Hänger nicht springen
  Pulses pulses{};
  if (mode_ != Mode::Off && mode_ != Mode::Estop) {
    const float maxStepDeg = (mode_ == Mode::Calibration ? kCalibrationSpeedDegS : kMaxSpeedDegS) * dtS;
    for (int i = 0; i < kJointCount; ++i) {
      if (!jointEnabled(i)) continue;
      float& angle = jointAngle(current_, i);
      angle += std::clamp(jointAngle(target_, i) - angle, -maxStepDeg, maxStepDeg);
    }
    current_ = motion::limit(current_);
    for (int i = 0; i < kJointCount; ++i)
      if (jointEnabled(i) && !dryRun_) pulses[i] = calibration_.pulseUs(i, jointAngle(current_, i));
  }
  modeTimeS_ += dtS;
  if (mode_ == Mode::Enabling && modeTimeS_ > static_cast<int>(motion::kLegCount) * kLegStaggerS) mode_ = Mode::Active;
  if (mode_ == Mode::Active) {
    bool resting = settled();
    for (const auto& leg : current_) resting = resting && leg.liftDeg <= motion::kRestLiftDeg + 0.5f;
    idleS_ = resting ? idleS_ + dtS : 0;
    if (idleS_ >= kIdleOffS) off();
  }
  return pulses;
}

}  // namespace servo
