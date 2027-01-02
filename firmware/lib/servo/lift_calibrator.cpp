#include "lift_calibrator.h"

#include <algorithm>
#include <cmath>

namespace servo {

namespace {

constexpr float kStartLiftDeg = motion::kLiftMinDeg, kEndLiftDeg = 16, kStepDeg = 0.5f;
constexpr float kFirstSettleS = 0.8f, kSettleS = 0.15f, kAverageS = 0.2f;
constexpr float kMinTiltDeg = 0.35f, kEnoughTiltDeg = 2, kMaxTiltDeg = 5, kMaxShiftDeg = 0.7f;
constexpr float kMinSlope = 0.15f, kMaxSlope = 1.2f, kMaxResidualDeg = 0.25f;
constexpr float kMinContactDeg = -1;  // darunter lag der Fuß schon beim Start auf

sense::Vec3f normalized(const sense::Vec3f& v) {
  const float n = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return n > 1e-6f ? sense::Vec3f{v.x / n, v.y / n, v.z / n} : sense::Vec3f{0, 0, 1};
}

// Über das Kreuzprodukt, weil acos bei kleinen Winkeln zu ungenau ist.
float angleDeg(const sense::Vec3f& a, const sense::Vec3f& b) {
  const float x = a.y * b.z - a.z * b.y, y = a.z * b.x - a.x * b.z, z = a.x * b.y - a.y * b.x;
  return std::atan2(std::sqrt(x * x + y * y + z * z), a.x * b.x + a.y * b.y + a.z * b.z) * 57.29578f;
}

constexpr int liftJoint(int leg) { return leg * 2 + 1; }

}  // namespace

bool LiftCalibrator::start(Controller& controller, bool imuFound) {
  if (state_ == State::Running || controller.mode() != Mode::Calibration || !imuFound) return false;
  original_ = controller.calibration();
  Calibration raised = original_;
  for (int leg = 0; leg < motion::kLegCount; ++leg) raised.joints[liftJoint(leg)].trimDeg -= kLiftSearchMarginDeg;
  if (!raised.problem().empty()) return false;
  controller.calibrationShiftTrims(raised);
  state_ = State::Running;
  phase_ = Phase::Baseline;
  message_ = "sucht den Boden";
  leg_ = 0;
  moveTo(controller, kStartLiftDeg, kFirstSettleS);
  return true;
}

void LiftCalibrator::moveTo(Controller& controller, float liftDeg, float settleS) {
  motion::Pose pose;
  pose.fill({0, kStartLiftDeg});
  pose[leg_].liftDeg = liftDeg_ = liftDeg;
  controller.calibrationMoveTo(pose);
  waitS_ = settleS;
  averageS_ = 0;
  sum_ = {};
}

void LiftCalibrator::fail(Controller& controller, const char* message) {
  if (controller.mode() == Mode::Calibration) return land(controller, original_, State::Failed, message);
  state_ = State::Failed;  // schon stromlos
  message_ = message;
  controller.setCalibration(original_);
}

// Fährt erst langsam dorthin, wo mit den neuen Nullpunkten 0 Grad ist, und übernimmt sie dann.
void LiftCalibrator::land(Controller& controller, const Calibration& calibration, State state, const char* message) {
  landing_ = calibration;
  landingState_ = state;
  message_ = message;
  phase_ = Phase::Landing;
  motion::Pose pose;
  for (int leg = 0; leg < motion::kLegCount; ++leg)
    pose[leg] = {0, calibration.joints[liftJoint(leg)].trimDeg - controller.calibration().joints[liftJoint(leg)].trimDeg};
  controller.calibrationMoveTo(pose);
}

void LiftCalibrator::step(Controller& controller, float dtS, const sense::Vec3f* up) {
  if (state_ != State::Running) return;
  if (controller.mode() != Mode::Calibration) return fail(controller, "abgebrochen");
  if (phase_ == Phase::Landing) {
    if (!controller.settled()) return;
    controller.calibrationShiftTrims(landing_);
    state_ = landingState_;
    if (state_ == State::Done) leg_ = -1;
    return;
  }
  if (!up) return fail(controller, "Lagesensor antwortet nicht");
  if (!controller.settled()) return;
  waitS_ -= dtS;
  if (waitS_ > 0) return;
  sum_ = {sum_.x + up->x, sum_.y + up->y, sum_.z + up->z};
  averageS_ += dtS;
  if (averageS_ < kAverageS) return;
  const sense::Vec3f mean = normalized(sum_);

  if (phase_ == Phase::Baseline) {
    if (leg_ == 0) firstBaseline_ = mean;
    if (angleDeg(firstBaseline_, mean) > kMaxShiftDeg) return fail(controller, "BOB wurde bewegt");
    baseline_ = mean;
    pointCount_ = 0;
    phase_ = Phase::Sweep;
    return moveTo(controller, kStartLiftDeg + kStepDeg, kSettleS);
  }
  const float tiltDeg = angleDeg(baseline_, mean);
  if (tiltDeg > kMaxTiltDeg) return fail(controller, "BOB kippt zu stark");
  if (tiltDeg >= kMinTiltDeg && pointCount_ < static_cast<int>(points_.size())) points_[pointCount_++] = {liftDeg_, tiltDeg};
  if (tiltDeg >= kEnoughTiltDeg || liftDeg_ >= kEndLiftDeg) return finishLeg(controller);
  moveTo(controller, liftDeg_ + kStepDeg, kSettleS);
}

void LiftCalibrator::finishLeg(Controller& controller) {
  if (pointCount_ < 3) return fail(controller, "kein Boden gefunden, BOB muss flach auf dem Tisch liegen");
  // Gerade durch die Messpunkte. Wo sie die Neigung null schneidet, hat der Fuß den Tisch berührt.
  float meanLift = 0, meanTilt = 0, sumLL = 0, sumLT = 0, sumRR = 0;
  for (int i = 0; i < pointCount_; ++i) {
    meanLift += points_[i].liftDeg / pointCount_;
    meanTilt += points_[i].tiltDeg / pointCount_;
  }
  for (int i = 0; i < pointCount_; ++i) {
    const float l = points_[i].liftDeg - meanLift;
    sumLL += l * l;
    sumLT += l * (points_[i].tiltDeg - meanTilt);
  }
  const float slope = sumLT / sumLL;
  for (int i = 0; i < pointCount_; ++i) {
    const float r = points_[i].tiltDeg - meanTilt - slope * (points_[i].liftDeg - meanLift);
    sumRR += r * r;
  }
  if (!(slope > kMinSlope && slope < kMaxSlope) || std::sqrt(sumRR / pointCount_) > kMaxResidualDeg)
    return fail(controller, "Messung zu ungenau, bitte wiederholen");
  const float contactDeg = meanLift - meanTilt / slope;
  if (contactDeg < kMinContactDeg) return fail(controller, "Fuss lag schon auf, Nullpunkt erst grob einstellen");
  foundTrimDeg_[leg_] = original_.joints[liftJoint(leg_)].trimDeg - kLiftSearchMarginDeg + contactDeg - kContactLiftDeg;

  if (leg_ + 1 < motion::kLegCount) {
    ++leg_;
    phase_ = Phase::Baseline;
    return moveTo(controller, kStartLiftDeg, kFirstSettleS);
  }
  Calibration result = original_;
  for (int leg = 0; leg < motion::kLegCount; ++leg) result.joints[liftJoint(leg)].trimDeg = foundTrimDeg_[leg];
  if (!result.problem().empty()) return fail(controller, "Nullpunkt zu weit verschoben, Hebel umstecken");
  land(controller, result, State::Done, "Heber eingestellt, jetzt speichern");
}

}  // namespace servo
