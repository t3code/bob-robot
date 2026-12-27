#include "brain.h"

#include <algorithm>
#include <cmath>

namespace brain {
namespace {

constexpr float kWakeBlendS = 0.5f;
constexpr float kDriveSlewPerS = 2.5f;
constexpr float kBodySlewPerS = 4.0f;
constexpr float kWalkBlendS = 0.4f;
constexpr float kWalkHoldS = 1.0f;  // so lange in Laufstellung warten, falls es gleich weitergeht
constexpr float kMoving = 0.02f;
constexpr float kMaxBodyTiltDeg = 8;
constexpr float kHeightRangeDeg = 12;
constexpr float kGestureAbortS = 0.35f;
constexpr float kStickInterrupts = 0.25f;  // so weit muss der Lauf-Stick ausgelenkt sein, um eine Geste abzubrechen

float unit(float v) { return std::isfinite(v) ? std::clamp(v, -1.0f, 1.0f) : 0; }
void slew(float& value, float goal, float maxStep) { value += std::clamp(goal - value, -maxStep, maxStep); }

float angleDeg(const sense::Vec3f& a, const sense::Vec3f& b) {
  const float dot = a.x * b.x + a.y * b.y + a.z * b.z;
  const float la = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z), lb = std::sqrt(b.x * b.x + b.y * b.y + b.z * b.z);
  if (la < 1e-3f || lb < 1e-3f) return 0;
  return std::acos(std::clamp(dot / (la * lb), -1.0f, 1.0f)) * 57.29578f;
}

}  // namespace

const char* stateName(State state) {
  switch (state) {
    case State::Rest: return "RUHE";
    case State::Waking: return "WACHT AUF";
    case State::Active: return "AKTIV";
    case State::Sleeping: return "LEGT SICH HIN";
    case State::Fallen: return "UMGEKIPPT";
  }
  return "?";
}

bool Brain::powerOn(servo::Controller& controller, bool dryRun) {
  if (state_ != State::Rest || !controller.activate(dryRun)) return false;
  state_ = State::Waking;
  stateTimeS_ = tiltTimeS_ = gaitTimeS_ = walkBlend_ = 0;
  sinceWalkS_ = driveAgeS_ = 1e6f;
  wanted_ = smooth_ = {};
  offPending_ = false;
  gesture_ = -1;
  gestureRunning_ = gestureAborting_ = false;
  startPose_ = controller.pose();
  return true;
}

void Brain::powerOff(servo::Controller& controller) {
  if (state_ == State::Rest || state_ == State::Fallen) controller.off();
  else offPending_ = true;  // Aufwachen läuft zu Ende, Laufen wird erst sanft beendet
}

void Brain::setDrive(const Drive& d) {
  wanted_ = {unit(d.forward), unit(d.turnLeft), unit(d.roll), unit(d.pitch), unit(d.height)};
  driveAgeS_ = 0;
}

bool Brain::playGesture(int index) {
  if (state_ != State::Active || offPending_ || gesture_ >= 0 || index < 0 || index >= kGestureCount) return false;
  gesture_ = index;
  gestureRunning_ = gestureAborting_ = false;
  return true;
}

motion::Pose Brain::withGesture(const motion::Pose& stand, float dtS) {
  if (gesture_ < 0) return stand;
  const Drive now = command();
  const bool interrupted = offPending_ || std::fabs(now.forward) + std::fabs(now.turnLeft) > kStickInterrupts;
  if (!gestureRunning_) {
    if (interrupted) gesture_ = -1;
    if (interrupted || !still()) return stand;
    gestureRunning_ = true;
    gestureTimeS_ = 0;
    gestureBlend_ = 1;
  }
  gestureAborting_ |= interrupted;
  gestureTimeS_ += dtS;
  if (gestureAborting_) gestureBlend_ -= dtS / kGestureAbortS;
  if (gestureBlend_ <= 0 || gestureTimeS_ >= gestureDurationS(kGestures[gesture_])) {
    gesture_ = -1;
    gestureRunning_ = false;
    return stand;
  }
  const float u = gestureBlend_;
  return motion::blend(stand, gesturePose(kGestures[gesture_], gestureTimeS_), u * u * (3 - 2 * u));
}

void Brain::setPeriod(float periodS) {
  if (!std::isfinite(periodS)) return;
  const float next = std::clamp(periodS, kMinPeriodS, kMaxPeriodS);
  gaitTimeS_ *= next / periodS_;  // Phase bleibt gleich, sonst springen die Beine
  periodS_ = next;
}

bool Brain::still() const {
  return walkBlend_ <= 0 && std::fabs(smooth_.roll) + std::fabs(smooth_.pitch) + std::fabs(smooth_.height) < 1e-3f;
}

motion::Pose Brain::activePose(float dtS) {
  driveAgeS_ += dtS;
  const bool stop = offPending_ || gesture_ >= 0 || driveAgeS_ > kDriveTimeoutS;
  const Drive goal = stop ? Drive{} : wanted_;
  slew(smooth_.forward, goal.forward, kDriveSlewPerS * dtS);
  slew(smooth_.turnLeft, goal.turnLeft, kDriveSlewPerS * dtS);
  slew(smooth_.roll, goal.roll, kBodySlewPerS * dtS);
  slew(smooth_.pitch, goal.pitch, kBodySlewPerS * dtS);
  slew(smooth_.height, goal.height, kBodySlewPerS / 2 * dtS);

  const bool moving = std::fabs(smooth_.forward) + std::fabs(smooth_.turnLeft) > kMoving;
  sinceWalkS_ = moving ? 0 : sinceWalkS_ + dtS;
  const bool holdWalkStance = moving || (!offPending_ && gesture_ < 0 && sinceWalkS_ < kWalkHoldS);
  slew(walkBlend_, holdWalkStance ? 1 : 0, dtS / kWalkBlendS);
  if (moving) gaitTimeS_ = std::fmod(gaitTimeS_ + dtS, periodS_);
  else if (walkBlend_ <= 0) gaitTimeS_ = 0;

  const float heightDeg = motion::kStandLiftDeg + smooth_.height * kHeightRangeDeg;
  motion::BodyPose body;
  body.heightLiftDeg = heightDeg;
  body.rollDeg = smooth_.roll * kMaxBodyTiltDeg;
  body.pitchDeg = smooth_.pitch * kMaxBodyTiltDeg;
  motion::GaitParams gait;
  gait.forward = smooth_.forward;
  gait.turnLeft = smooth_.turnLeft;
  gait.heightLiftDeg = std::max(heightDeg, motion::kSwingLiftDeg + 10);
  gait.periodS = periodS_;
  return motion::blend(motion::bodyPose(body), motion::gait(gaitTimeS_, gait), walkBlend_);
}

void Brain::checkFall(servo::Controller& controller, float dtS, const sense::Vec3f* up) {
  if (!up) {
    tiltTimeS_ = 0;
    return;
  }
  const float tiltDeg = angleDeg(*up, level_);
  if (state_ == State::Fallen) {
    tiltTimeS_ = tiltDeg < kUprightTiltDeg ? tiltTimeS_ + dtS : 0;
    if (tiltTimeS_ > kUprightAfterS) state_ = State::Rest;  // aufstehen nur auf Befehl
  } else if (state_ != State::Rest) {
    tiltTimeS_ = tiltDeg > kFallenTiltDeg ? tiltTimeS_ + dtS : 0;
    if (tiltTimeS_ > kFallenAfterS) {
      controller.off();
      state_ = State::Fallen;
      tiltTimeS_ = 0;
    }
  }
}

void Brain::step(servo::Controller& controller, float dtS, const sense::Vec3f* up) {
  checkFall(controller, dtS, up);
  if (state_ == State::Rest || state_ == State::Fallen) return;
  if (controller.mode() == servo::Mode::Enabling) return;
  if (controller.mode() != servo::Mode::Active) {  // NOT-HALT oder von außen abgeschaltet
    state_ = State::Rest;
    return;
  }

  stateTimeS_ += dtS;
  switch (state_) {
    case State::Waking: {
      const float u = std::min(stateTimeS_ / kWakeBlendS, 1.0f);
      controller.setTarget(motion::blend(startPose_, motion::powerOn(stateTimeS_), u * u * (3 - 2 * u)));
      if (stateTimeS_ >= motion::kPowerOnDurationS) {
        state_ = State::Active;
        stateTimeS_ = 0;
      }
      break;
    }
    case State::Active:
      controller.setTarget(withGesture(activePose(dtS), dtS));
      if (offPending_ && gesture_ < 0 && still()) {
        state_ = State::Sleeping;
        stateTimeS_ = 0;
      }
      break;
    case State::Sleeping:
      controller.setTarget(motion::powerOff(stateTimeS_));
      if (stateTimeS_ >= motion::kPowerOffDurationS && controller.settled()) {
        controller.off();
        state_ = State::Rest;
      }
      break;
    default: break;
  }
}

}  // namespace brain
