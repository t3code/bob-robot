#include "wireframe.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "bob_wire.h"

namespace ui {
namespace {

constexpr float kRadPerDeg = 0.01745329f;
constexpr float kCameraYawDeg = 32, kCameraTiltDeg = 24;
constexpr float kViewWidthMm = 296;
constexpr float kPictureRatio = 248.0f / 180;  // in diesem Seitenverhältnis füllt das Modell das Bild
constexpr float kLinkRadialMm = 36, kLinkHeightMm = 31.8f, kFootSideMm = 6.4f;

struct Frame {  // Drehung um z (Hüfte), dann um y (Heben), plus Ursprung
  float cz, sz, cy, sy;
  Point3 origin;
  Point3 apply(float x, float y, float z) const {
    const float rx = x * cy + z * sy, rz = z * cy - x * sy;
    return {origin.x + rx * cz - y * sz, origin.y + rx * sz + y * cz, origin.z + rz};
  }
};

struct LegFrames {
  Frame hip, thigh, link, foot;
  bool variantA;
};

LegFrames legFrames(motion::Leg leg, const motion::LegAngles& a) {
  const bool front = leg == motion::LF || leg == motion::RF;
  const bool left = leg == motion::LF || leg == motion::LR;
  LegFrames f;
  f.variantA = leg == motion::LF || leg == motion::RR;
  const float yaw = ((left ? 90 : 270) + (f.variantA ? -a.hipOutDeg : a.hipOutDeg)) * kRadPerDeg;
  const float lift = a.liftDeg * kRadPerDeg;
  const float side = f.variantA ? -kFootSideMm : kFootSideMm;
  f.hip = {std::cos(yaw), std::sin(yaw), 1, 0, {front ? motion::kHipXyMm : -motion::kHipXyMm,
                                                left ? motion::kHipXyMm : -motion::kHipXyMm, 0}};
  f.thigh = f.link = f.hip;
  f.thigh.cy = f.link.cy = std::cos(lift);
  f.thigh.sy = f.link.sy = std::sin(lift);
  f.thigh.origin = f.hip.apply(motion::kHipToKneeMm, 0, motion::kKneeAboveHipMm);
  f.link.origin = f.hip.apply(kLinkRadialMm, side, kLinkHeightMm);
  f.foot = f.hip;  // das Parallelogramm hält den Fuß senkrecht
  f.foot.origin = f.thigh.apply(motion::kThighMm, side, 0);
  return f;
}

}  // namespace

Point3 solePoint(motion::Leg leg, const motion::LegAngles& angles) {
  return legFrames(leg, angles).foot.apply(motion::kSoleRadialMm, 0, -motion::kAnkleToSoleMm);
}

Wireframe::Pixel Wireframe::project(const Point3& p) const {
  static const float cy = std::cos(kCameraYawDeg * kRadPerDeg), sy = std::sin(kCameraYawDeg * kRadPerDeg);
  static const float ct = std::cos(kCameraTiltDeg * kRadPerDeg), st = std::sin(kCameraTiltDeg * kRadPerDeg);
  // Blick von vorn: links am Roboter liegt im Bild rechts.
  const float right = p.y * cy + p.x * sy;
  const float toward = p.x * cy - p.y * sy;
  const float up = (p.z - groundZ_) * ct - toward * st;
  const float scale = std::min<float>(width_, height_ * kPictureRatio) / kViewWidthMm;
  return {static_cast<int>(std::lround(width_ * 0.5f + right * scale)),
          static_cast<int>(std::lround(height_ * 0.71f - up * scale))};
}

Point3 Wireframe::tilt(const Point3& p) const {
  const float x = p.x * cosPitch_ - p.z * sinPitch_, z = p.x * sinPitch_ + p.z * cosPitch_;
  return {x, p.y * cosRoll_ - z * sinRoll_, p.y * sinRoll_ + z * cosRoll_};
}

void Wireframe::line(Pixel a, Pixel b, uint16_t color) {
  const int dx = std::abs(b.x - a.x), dy = -std::abs(b.y - a.y);
  const int sx = a.x < b.x ? 1 : -1, sy = a.y < b.y ? 1 : -1;
  int error = dx + dy;
  for (;;) {
    if (a.x >= 0 && a.x < width_ && a.y >= 0 && a.y < height_) pixels_[a.y * width_ + a.x] = color;
    if (a.x == b.x && a.y == b.y) return;
    const int e2 = 2 * error;
    if (e2 >= dy) error += dy, a.x += sx;
    if (e2 <= dx) error += dx, a.y += sy;
  }
}

void Wireframe::draw(const motion::Pose& pose, float travelMm, const WireframeStyle& style, float rollDeg, float pitchDeg) {
  cosRoll_ = std::cos(rollDeg * kRadPerDeg), sinRoll_ = std::sin(rollDeg * kRadPerDeg);
  cosPitch_ = std::cos(pitchDeg * kRadPerDeg), sinPitch_ = std::sin(pitchDeg * kRadPerDeg);
  std::fill(pixels_, pixels_ + width_ * height_, style.background);

  float soleZ[motion::kLegCount], lowestZ = 1000;  // im Körpersystem: angehoben ist ein Bein, nicht der schräge Tisch
  groundZ_ = 1000;
  for (int i = 0; i < motion::kLegCount; ++i) {
    const motion::Vec3 foot = motion::footPosition(static_cast<motion::Leg>(i), pose[i]);
    soleZ[i] = foot.zMm;
    lowestZ = std::min(lowestZ, foot.zMm);
    groundZ_ = std::min(groundZ_, tilt({foot.xMm, foot.yMm, foot.zMm}).z);
  }

  constexpr float kGridMm = 40, kGridHalfMm = 120;
  const float shift = travelMm - std::floor(travelMm / kGridMm) * kGridMm;
  for (float x = -kGridHalfMm; x < kGridHalfMm; x += kGridMm)
    line(project({x + kGridMm - shift, -kGridHalfMm, groundZ_}), project({x + kGridMm - shift, kGridHalfMm, groundZ_}),
         style.ground);

  auto part = [&](const auto& segments, const Frame& f, uint16_t color) {
    for (const auto& s : segments)
      line(project(tilt(f.apply(s.x0 * 0.1f, s.y0 * 0.1f, s.z0 * 0.1f))), project(tilt(f.apply(s.x1 * 0.1f, s.y1 * 0.1f, s.z1 * 0.1f))),
           color);
  };
  part(bob_wire::base, Frame{1, 0, 1, 0, {0, 0, 0}}, style.body);
  for (int i = 0; i < motion::kLegCount; ++i) {
    const LegFrames f = legFrames(static_cast<motion::Leg>(i), pose[i]);
    const uint16_t color = soleZ[i] > lowestZ + 4 ? style.swingLeg : style.leg;
    if (f.variantA) {
      part(bob_wire::hip_A, f.hip, style.body);
      part(bob_wire::thigh_A, f.thigh, color);
      part(bob_wire::link_A, f.link, color);
      part(bob_wire::foot_A, f.foot, color);
    } else {
      part(bob_wire::hip_B, f.hip, style.body);
      part(bob_wire::thigh_B, f.thigh, color);
      part(bob_wire::link_B, f.link, color);
      part(bob_wire::foot_B, f.foot, color);
    }
  }
}

}  // namespace ui
