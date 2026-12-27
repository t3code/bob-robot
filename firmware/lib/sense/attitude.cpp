#include "attitude.h"

#include <algorithm>
#include <cmath>

namespace sense {
namespace {

constexpr float kDegPerRad = 57.29578f;
constexpr float kTimeConstantS = 0.5f;
constexpr int kBiasSamples = 100;            // 1 s bei 100 Hz
constexpr float kMaxStillSpreadDps = 1.5f;
constexpr float kMaxBiasDps = 15.0f;         // mehr ist eine echte, gleichmäßige Drehung
constexpr float kMaxAccelErrorG = 0.25f;  // darüber ist es Bewegung, nicht Schwerkraft

float length(const Vec3f& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

}  // namespace

Vec3f rotateClockwise(const Vec3f& v, float deg) {
  const float c = std::cos(deg / kDegPerRad), s = std::sin(deg / kDegPerRad);
  return {v.x * c + v.y * s, v.y * c - v.x * s, v.z};
}

Vec3f GyroBias::correct(const Vec3f& g) {
  if (count_ == 0) {
    sum_ = {};
    min_ = max_ = g;
  }
  sum_ = {sum_.x + g.x, sum_.y + g.y, sum_.z + g.z};
  min_ = {std::min(min_.x, g.x), std::min(min_.y, g.y), std::min(min_.z, g.z)};
  max_ = {std::max(max_.x, g.x), std::max(max_.y, g.y), std::max(max_.z, g.z)};
  const float spread = std::max({max_.x - min_.x, max_.y - min_.y, max_.z - min_.z});
  if (spread > kMaxStillSpreadDps) {
    count_ = 0;
  } else if (++count_ == kBiasSamples) {
    count_ = 0;
    const Vec3f mean = {sum_.x / kBiasSamples, sum_.y / kBiasSamples, sum_.z / kBiasSamples};
    if (length(mean) < kMaxBiasDps) {
      bias_ = mean;
      known_ = true;
    }
  }
  return {g.x - bias_.x, g.y - bias_.y, g.z - bias_.z};
}

void Attitude::update(const Vec3f& accelG, const Vec3f& gyroDps, float dtS) {
  const float g = length(accelG);
  const bool usable = std::fabs(g - 1) < kMaxAccelErrorG;
  if (!started_) {
    if (!usable) return;
    up_ = {accelG.x / g, accelG.y / g, accelG.z / g};
    started_ = true;
    return;
  }
  // Ein raumfester Vektor dreht sich im Sensorsystem entgegen der Drehrate.
  const float wx = gyroDps.x / kDegPerRad, wy = gyroDps.y / kDegPerRad, wz = gyroDps.z / kDegPerRad;
  Vec3f v = {up_.x + (up_.y * wz - up_.z * wy) * dtS, up_.y + (up_.z * wx - up_.x * wz) * dtS,
             up_.z + (up_.x * wy - up_.y * wx) * dtS};
  if (usable) {
    const float k = dtS / (kTimeConstantS + dtS);
    v = {v.x + (accelG.x / g - v.x) * k, v.y + (accelG.y / g - v.y) * k, v.z + (accelG.z / g - v.z) * k};
  }
  const float n = length(v);
  if (n > 1e-3f) up_ = {v.x / n, v.y / n, v.z / n};
}

float Attitude::rollDeg() const { return std::atan2(up_.y, up_.z) * kDegPerRad; }
float Attitude::pitchDeg() const { return std::atan2(-up_.x, std::hypot(up_.y, up_.z)) * kDegPerRad; }

BodyAttitude bodyAttitude(const Vec3f& up, const Vec3f& level) {
  auto roll = [](const Vec3f& v) { return std::atan2(-v.x, std::hypot(v.y, v.z)) * kDegPerRad; };
  auto pitch = [](const Vec3f& v) { return std::atan2(v.y, v.z) * kDegPerRad; };
  float pitchDeg = pitch(up) - pitch(level);
  if (pitchDeg > 180) pitchDeg -= 360;
  if (pitchDeg < -180) pitchDeg += 360;
  return {roll(up) - roll(level), pitchDeg};
}

}  // namespace sense
