#include "walker.h"

#include <algorithm>
#include <cmath>

namespace motion {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kStill = 0.02;     // darunter gilt das Tempo als null
constexpr double kPlacedMm = 1.5;   // so genau steht ein Fuß an seinem Platz
constexpr double kPostureS = 0.4;   // Übergang Stand <-> Laufhaltung und Richtungswechsel
constexpr double kChangeS = 0.25;
constexpr std::array<double, kLegCount> kFront = {1, 1, -1, -1};
constexpr std::array<double, kLegCount> kLeft = {1, -1, 1, -1};
constexpr std::array<double, kLegCount> kOffset = {0.5, 0, 0, 0.5};

double clamp(double v, double lo, double hi) { return v > lo ? (v < hi ? v : hi) : lo; }
double rad(double deg) { return deg * kPi / 180; }
// Winkelfunktionen in float: der ESP32-S3 rechnet nur das schnell, und es reicht.
double sine(double r) { return std::sin(static_cast<float>(r)); }
double cosine(double r) { return std::cos(static_cast<float>(r)); }
double wrap(double cycles) { return cycles - std::floor(cycles); }

double smoother(double u) {
  u = clamp(u, 0, 1);
  return u * u * u * (u * (6 * u - 15) + 10);
}

double reachMm(double liftDeg) { return kHipToKneeMm + kThighMm * cosine(rad(liftDeg)) + kSoleRadialMm; }
double outMm(double hipDeg, double liftDeg) { return reachMm(liftDeg) * sine(rad(hipDeg)) + kSoleOutwardMm * cosine(rad(hipDeg)); }

double hipForDeg(double out, double liftDeg) {
  const float r = static_cast<float>(reachMm(liftDeg));
  const float length = std::hypot(r, kSoleOutwardMm);
  return (std::asin(static_cast<float>(clamp(out / length, -1, 1))) - std::atan2(kSoleOutwardMm, r)) * 180 / kPi;
}

double liftForDropDeg(double dropMm) {
  return std::asin(static_cast<float>(clamp(dropMm / kThighMm, sine(rad(kLiftMinDeg)), sine(rad(kLiftMaxDeg))))) * 180 / kPi;
}

// even 0: Polynom 5. Grades, ganz weich. even 1: 3. Grades, geringere Spitzengeschwindigkeit.
double swingPath(double u, double x0, double x1, double v0, double v1, double even) {
  const double d = x1 - x0, u3 = u * u * u;
  const double cubic = x0 + u * (v0 + u * ((3 * d - 2 * v0 - v1) + u * (v0 + v1 - 2 * d)));
  const double quintic = x0 + v0 * u + u3 * ((10 * d - 6 * v0 - 4 * v1) + u * ((-15 * d + 8 * v0 + 7 * v1) + u * (6 * d - 3 * v0 - 3 * v1)));
  return quintic + even * (cubic - quintic);
}

}  // namespace

void Walker::reset() {
  params_ = goal_;
  v_ = w_ = {};
  phase_ = accel_ = walk_ = heading_ = 0;
  stepping_ = false;
  const double home = outMm(0, kStandLiftDeg);
  for (int i = 0; i < kLegCount; ++i) footMm_[i] = startMm_[i] = kFront[i] * home;
  liftMm_.fill(0);
  swinging_.fill(false);
}

void Walker::ramp(Ramp& r, double goal, double dtS) const {
  const bool slower = std::fabs(goal) < std::fabs(r.raw) || goal * r.raw < 0;
  const double timeS = slower ? params_.stopS : params_.startS;
  r.raw += clamp(goal - r.raw, -dtS / timeS, dtS / timeS);
  r.soft += (r.raw - r.soft) * std::min(1.0, dtS / (0.22 * timeS));  // rundet beide Enden der Rampe ab
  if (r.raw == 0 && std::fabs(r.soft) < 0.004) r.soft = 0;
}

Pose Walker::step(double dtS, float forward, float turnLeft, float raiseDeg, const Overlay& overlay) {
  auto* now = reinterpret_cast<float*>(&params_);
  const auto* goalValue = reinterpret_cast<const float*>(&goal_);
  for (int i = 0; i < kWalkParamCount; ++i) now[i] += (goalValue[i] - now[i]) * static_cast<float>(std::min(1.0, dtS / kChangeS));
  const WalkParams& p = params_;

  const double before = v_.soft;
  ramp(v_, clamp(forward, -1, 1), dtS);
  ramp(w_, clamp(turnLeft, -1, 1), dtS);
  if (dtS > 0) accel_ += ((v_.soft - before) / dtS - accel_) * std::min(1.0, dtS / 0.08);
  const double v = v_.soft, w = w_.soft;
  const double speed = std::min(1.0, std::fabs(v) + std::fabs(w));
  const bool moving = speed > kStill;
  walk_ = clamp(walk_ + clamp((moving ? 1.0 : 0.0) - walk_, -dtS / kPostureS, dtS / kPostureS), 0, 1);
  const double periodS = p.periodS * (1 + p.slow * (1 - speed));
  const double duty = std::min(0.8, p.duty + p.relax * (1 - speed));
  const double topMmS = p.strokeMm / (static_cast<double>(p.duty) * p.periodS);  // Körpertempo bei vollem Ausschlag

  // Rückwärts ist das Spiegelbild von vorwärts: Schrittfolge, Wiegen und Versatz drehen sich mit um.
  if (moving) {
    const double want = v / (std::fabs(v) + std::fabs(w));
    heading_ = stepping_ ? heading_ + clamp(want - heading_, -dtS / kPostureS, dtS / kPostureS) : want;
  }
  const double heightDeg = kStandLiftDeg + (p.heightDeg - kStandLiftDeg) * smoother(walk_) + raiseDeg;
  const double home = outMm(moving ? p.centerDeg : 0, heightDeg);
  std::array<double, kLegCount> side, goal;
  bool settled = true;
  for (int i = 0; i < kLegCount; ++i) {
    side[i] = clamp(v - kLeft[i] * w, -1, 1) * topMmS;
    goal[i] = kFront[i] * home + (moving ? p.rakeMm * heading_ : 0) + side[i] * duty * periodS / 2;
    settled = settled && !swinging_[i] && std::fabs(footMm_[i] - goal[i]) < kPlacedMm;
  }
  if (moving) {
    stepping_ = true;
  } else if (settled) {
    stepping_ = false;
    phase_ = 0;
  }
  if (stepping_) phase_ = wrap(phase_ + dtS / periodS);

  for (int i = 0; i < kLegCount; ++i) {
    const double ph = wrap(phase_ + kOffset[i] + p.lag * (1 - kFront[i] * heading_) / 2);
    bool swing = stepping_ && ph < 1 - duty;
    if (swing && !moving && !swinging_[i])  // beim Anhalten hebt nur noch ab, wer falsch steht
      swing = ph <= 1.5 * dtS / periodS && std::fabs(footMm_[i] - goal[i]) >= kPlacedMm;
    if (swing && !swinging_[i]) startMm_[i] = footMm_[i];
    swinging_[i] = swing;
    if (swing) {
      const double u = ph / (1 - duty);
      const double edge = -side[i] * (1 - duty) * periodS * p.retract;
      footMm_[i] = swingPath(u, startMm_[i], goal[i], edge, edge, p.even);
      const double far = clamp(std::fabs(goal[i] - startMm_[i]) / 10, 0, 1);  // kein Trampeln, wenn der Fuß schon richtig steht
      liftMm_[i] = p.raiseMm * far * (u < p.peak ? smoother(u / p.peak) : smoother((1 - u) / (1 - p.peak)));
    } else {
      footMm_[i] -= side[i] * dtS;
      liftMm_[i] = 0;
    }
  }

  const double turn = 2 * kPi * phase_;
  const double rollDeg = p.swayDeg * heading_ * speed * cosine(turn - 2 * kPi * p.swayPhase) + overlay.rollDeg;
  const double pitchDeg = p.nodDeg * speed * cosine(turn - 2 * kPi * p.nodPhase) - p.leanDeg * clamp(accel_ * 0.6, -1, 1) + overlay.pitchDeg;
  const double dropMm = overlay.heightMm + kThighMm * sine(rad(heightDeg)) + p.bobMm * speed * cosine(2 * turn);
  const double yMm = kHipXyMm + reachMm(heightDeg), sinPitch = sine(rad(pitchDeg)), sinRoll = sine(rad(rollDeg));
  Pose pose;
  for (int i = 0; i < kLegCount; ++i) {
    const double xMm = kFront[i] * kHipXyMm + footMm_[i];
    const double liftDeg = liftForDropDeg(dropMm + xMm * sinPitch + kLeft[i] * yMm * sinRoll - liftMm_[i]);
    pose[i] = {static_cast<float>(hipForDeg(kFront[i] * footMm_[i], liftDeg) + overlay.yawDeg * kLeft[i] * kFront[i]),
               static_cast<float>(liftDeg)};
  }
  return limit(pose);
}

}  // namespace motion
