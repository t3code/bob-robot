#include "character.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace motion {
namespace {

constexpr double kTwoPi = 6.28318530717958647692;
constexpr double kSpring = kTwoPi * 1.8;  // Nachschwingen: 1,8 Hz
constexpr double kDamping = 0.5;
constexpr double kEyesLeadS = 0.18;
constexpr double kFadeS = 0.35;
constexpr double kSettled = 0.02;

double clamp(double v, double lo, double hi) { return v > lo ? (v < hi ? v : hi) : lo; }

}  // namespace

// Werte wie MOODS in sim/character.py
const std::array<Mood, kMoodCount> kMoods = {{
    {"off", 0, 4.0f, 0, 0, 0, 0, 0, 0, 0, 0, 1},
    {"calm", 0.8f, 4.5f, 0, 0, 9, 4, 0, 0.6f, 0, 0, 1},
    {"curious", 0.9f, 3.4f, 1, 1, 3.5f, 8, 0, 1, 0.3f, 0.3f, 1},
    {"happy", 1.2f, 2.6f, 2, 1.5f, 5, 6, 1, 1.2f, 1.2f, 1.2f, 1},
    {"shy", 0.7f, 3.8f, -4, -2.5f, 6, 5, -2, 0.5f, 0, 0, 0.7f},
}};

int moodIndex(const char* id) {
  for (int i = 0; i < kMoodCount; ++i)
    if (!std::strcmp(kMoods[i].id, id)) return i;
  return -1;
}

float Character::random() {
  rng_ ^= rng_ << 13;
  rng_ ^= rng_ >> 17;
  rng_ ^= rng_ << 5;
  return static_cast<float>(rng_ >> 8) / 16777216.0f;
}

bool Character::quiet() const {
  return fade_ <= 0 && std::fabs(height_) < kSettled &&
         std::all_of(pos_.begin(), pos_.end(), [](double a) { return std::fabs(a) < kSettled; });
}

Overlay Character::step(double dtS, int mood, float amount, const Walker& walker, bool allowed) {
  const Mood& m = kMoods[mood >= 0 && mood < kMoodCount ? mood : kMoodOff];
  const bool on = allowed && amount > 0 && &m != &kMoods[kMoodOff];
  fade_ = clamp(fade_ + (on ? dtS : -dtS) / kFadeS, 0, 1);
  const double a = clamp(amount, 0, 1) * fade_;
  const double v = walker.forward(), w = walker.turnLeft(), walk = walker.walkShare();
  const double speed = std::min(1.0, std::fabs(v) + std::fabs(w));

  if (on && walker.standing() && m.lookS > 0) {
    if (hold_ > 0) {
      hold_ -= dtS;
      since_ += dtS;
      if (hold_ <= 0) {
        look_.fill(0);
        wait_ = m.lookS * (0.5 + random());
      }
    } else {
      wait_ -= dtS;
      if (wait_ <= 0) {
        const double side = random() < 0.5f ? 1 : -1;
        look_[0] = m.lookDeg * 0.35 * (2.0 * random() - 1);
        look_[1] = m.lookPitch + 2.0 * (2.0 * random() - 1);
        look_[2] = side * m.lookDeg * (0.5 + 0.5 * random());
        hold_ = 0.9 + 1.6 * random();
        since_ = 0;
      }
    }
  } else {
    look_.fill(0);
    hold_ = 0;
    wait_ = 0.5 * m.lookS;
  }
  gazeLeft_ = static_cast<float>(clamp(look_[2] / 8, -1, 1) * fade_);
  gazeUp_ = static_cast<float>(clamp((look_[1] + m.lookPitch) / 5, -1, 1) * fade_);
  const double follow = hold_ > 0 && since_ >= kEyesLeadS ? 1 : 0;

  breath_ += dtS / m.breathS;
  breath_ -= std::floor(breath_);
  const double turn = kTwoPi * walker.phase();
  const std::array<double, 3> target = {
      a * (follow * look_[0] - 3.0 * m.curve * w * (0.3 + 0.7 * std::fabs(v))),
      a * (follow * look_[1] + m.postureDeg * (1 - 0.7 * walk) - 0.8 * m.curve * clamp(0.5 * walker.acceleration(), -1, 1)),
      a * (follow * look_[2] + 4.0 * m.curve * w)};
  for (int i = 0; i < 3; ++i) {
    vel_[i] += dtS * (kSpring * kSpring * (target[i] - pos_[i]) - 2 * kDamping * kSpring * vel_[i]);
    pos_[i] += dtS * vel_[i];
  }
  height_ += clamp(a * m.postureMm - height_, -12 * dtS, 12 * dtS);
  const auto sine = [](double r) { return std::sin(static_cast<float>(r)); };
  const auto cosine = [](double r) { return std::cos(static_cast<float>(r)); };
  Overlay out;
  out.heightMm = static_cast<float>(height_ + a * (m.breathMm * sine(kTwoPi * breath_) * (1 - walk) + m.bounceMm * speed * cosine(2 * turn)));
  out.rollDeg = static_cast<float>(pos_[0] + a * m.swingDeg * walker.heading() * speed * cosine(turn));
  out.pitchDeg = static_cast<float>(pos_[1]);
  out.yawDeg = static_cast<float>(pos_[2]);
  return out;
}

}  // namespace motion
