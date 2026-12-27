#include "motion.h"

#include <cmath>

namespace motion {
namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kRadPerDeg = kPi / 180.0f;
constexpr std::array<float, kLegCount> kFront = {1, 1, -1, -1};
constexpr std::array<float, kLegCount> kLeft = {1, -1, 1, -1};

// NaN fällt auf die untere Grenze.
float clamp(float v, float lo, float hi) { return v > lo ? (v < hi ? v : hi) : lo; }
float sinDeg(float deg) { return std::sin(deg * kRadPerDeg); }
float cosDeg(float deg) { return std::cos(deg * kRadPerDeg); }

float smooth(float u) {
  u = clamp(u, 0, 1);
  return u * u * (3 - 2 * u);
}

float liftForDropDeg(float dropMm) {
  return std::asin(clamp(dropMm / kThighMm, sinDeg(kLiftMinDeg), sinDeg(kLiftMaxDeg))) / kRadPerDeg;
}

Pose atHeight(float liftDeg) {
  BodyPose body;
  body.heightLiftDeg = liftDeg;
  return bodyPose(body);
}

}  // namespace

Pose limit(const Pose& pose) {
  Pose q;
  for (int i = 0; i < kLegCount; ++i) {
    q[i].hipOutDeg = clamp(pose[i].hipOutDeg, kHipOutMinDeg, kHipOutMaxDeg);
    q[i].liftDeg = clamp(pose[i].liftDeg, kLiftMinDeg, kLiftMaxDeg);
  }
  constexpr Leg kSides[2][2] = {{LF, LR}, {RF, RR}};
  for (const auto& side : kSides) {
    float& front = q[side[0]].hipOutDeg;
    float& rear = q[side[1]].hipOutDeg;
    const float over = -(front + rear) - kPairInwardMaxDeg;
    if (over > 0) {
      front += over / 2;
      rear += over / 2;
    }
  }
  return q;
}

Pose blend(const Pose& a, const Pose& b, float u) {
  Pose p;
  for (int i = 0; i < kLegCount; ++i) {
    p[i].hipOutDeg = a[i].hipOutDeg + (b[i].hipOutDeg - a[i].hipOutDeg) * u;
    p[i].liftDeg = a[i].liftDeg + (b[i].liftDeg - a[i].liftDeg) * u;
  }
  return limit(p);
}

Vec3 footPosition(Leg leg, const LegAngles& angles) {
  const float r = kHipToKneeMm + kThighMm * cosDeg(angles.liftDeg) + kSoleRadialMm;
  const float s = sinDeg(angles.hipOutDeg);
  const float c = cosDeg(angles.hipOutDeg);
  const float out = r * s + kSoleOutwardMm * c;
  const float side = r * c - kSoleOutwardMm * s;
  return {kFront[leg] * (kHipXyMm + out), kLeft[leg] * (kHipXyMm + side),
          kKneeAboveHipMm - kThighMm * sinDeg(angles.liftDeg) - kAnkleToSoleMm};
}

float lowestClearanceMm(float liftDeg) { return kAnkleToSoleMm + kThighMm * sinDeg(liftDeg) - kKneeToLowestMm; }

Pose bodyPose(const BodyPose& body) {
  const float baseDropMm = kThighMm * sinDeg(body.heightLiftDeg);
  Pose p;
  for (int i = 0; i < kLegCount; ++i) {
    const Vec3 foot = footPosition(static_cast<Leg>(i), {body.hipOutDeg, body.heightLiftDeg});
    const float dropMm = baseDropMm + foot.xMm * sinDeg(body.pitchDeg) + foot.yMm * sinDeg(body.rollDeg);
    p[i] = {body.hipOutDeg + body.yawDeg * kLeft[i] * kFront[i], liftForDropDeg(dropMm)};
  }
  return limit(p);
}

Pose gait(float tS, const GaitParams& params) {
  // Das Knie sinkt im Verhältnis zum Körper, der Fuß hebt sich um kFootRaiseMm.
  const float swingLiftDeg = liftForDropDeg(kThighMm * sinDeg(params.heightLiftDeg) - kFootRaiseMm);
  Pose p;
  for (int i = 0; i < kLegCount; ++i) {
    const float amplitudeDeg = clamp(params.forward - kLeft[i] * params.turnLeft, -1, 1) * params.strokeDeg;
    const float cycles = tS / params.periodS + (i == RF || i == LR ? 0.0f : 0.5f);
    const float phase = cycles - std::floor(cycles);
    float position, up;
    if (phase < kSwingShare) {
      const float u = phase / kSwingShare;
      position = -1 + 2 * smooth((u - 0.25f) / 0.5f);
      up = smooth(u / 0.25f) * smooth((1 - u) / 0.25f);
    } else {
      position = 1 - 2 * smooth((phase - kSwingShare) / (1 - kSwingShare));
      up = 0;
    }
    const float moving = clamp(std::fabs(amplitudeDeg) / 4.0f, 0, 1);  // im Stand nicht trampeln
    p[i] = {kWalkHipCenterDeg + kFront[i] * amplitudeDeg * position,
            params.heightLiftDeg - (params.heightLiftDeg - swingLiftDeg) * up * moving};
  }
  return limit(p);
}

Pose hula(float tS, float durationS, float amplitudeDeg, float heightLiftDeg, int turns) {
  const float u = clamp(tS / durationS, 0, 1);
  const float a = amplitudeDeg * smooth(u / 0.2f) * smooth((1 - u) / 0.2f);
  const float angle = 2 * kPi * static_cast<float>(turns) * u;
  BodyPose body;
  body.heightLiftDeg = heightLiftDeg;
  body.rollDeg = a * std::cos(angle);
  body.pitchDeg = a * std::sin(angle);
  body.yawDeg = 0.8f * a * std::sin(angle);
  return bodyPose(body);
}

Pose powerOn(float tS) {
  constexpr float kOvershootDeg = 5.0f;
  if (tS < 0.5f) return atHeight(kRestLiftDeg + 3 * std::sin(kPi * tS / 0.5f));
  if (tS < 1.4f) return blend(atHeight(kRestLiftDeg), atHeight(kStandLiftDeg + kOvershootDeg), smooth((tS - 0.5f) / 0.9f));
  if (tS < 1.7f) return blend(atHeight(kStandLiftDeg + kOvershootDeg), atHeight(kStandLiftDeg), smooth((tS - 1.4f) / 0.3f));
  if (tS < 1.9f) return atHeight(kStandLiftDeg);
  return hula(tS - 1.9f);
}

Pose powerOff(float tS) {
  const Pose stand = atHeight(kStandLiftDeg);
  const Pose sigh = atHeight(kStandLiftDeg + 4);
  BodyPose slumpBody;
  slumpBody.heightLiftDeg = 18;
  slumpBody.pitchDeg = 2;
  const Pose slump = bodyPose(slumpBody);
  if (tS < 0.4f) return blend(stand, sigh, smooth(tS / 0.4f));
  if (tS < 1.1f) return blend(sigh, slump, smooth((tS - 0.4f) / 0.7f));
  if (tS < 1.4f) return slump;
  return blend(slump, atHeight(kRestLiftDeg), smooth((tS - 1.4f) / 0.8f));
}

}  // namespace motion
