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
constexpr double kFadeS = 0.5;
constexpr float kLookShare = 0.6f, kShiftShare = 0.2f;  // der Rest ist Atmen
constexpr float kAgain = 0.3f;                          // so oft schaut er gleich noch zur anderen Seite
constexpr double kSettled = 0.1;  // Grad, mm: kleiner als ein Schritt des Servosignals

double clamp(double v, double lo, double hi) { return v > lo ? (v < hi ? v : hi) : lo; }

double smoother(double u) {
  u = clamp(u, 0, 1);
  return u * u * u * (u * (6 * u - 15) + 10);
}

}  // namespace

// Werte wie MOODS in sim/character.py
const std::array<Mood, kMoodCount> kMoods = {{
    {"off", 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1},
    {"calm", 5, 9, 0, 1.5f, 2.5f, 3.5f, 0, 0, 0.6f, 0, 0, 1},
    {"curious", 2.5f, 11, 0, 1, 3, 3.5f, 0.5f, 1, 1, 0.3f, 0.3f, 1},
    {"happy", 3, 10, 1, 0.9f, 3.5f, 4, 0.5f, 1.5f, 1.2f, 1.2f, 1.2f, 1},
    {"shy", 4, 9, -2, 1.7f, 2, 3, -4, -2.5f, 0.5f, 0, 0, 0.7f},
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

void Character::go(const std::array<double, 4>& goal, double moveS) {
  start_ = now_;
  goal_ = goal;
  since_ = 0;
  move_ = moveS;
}

void Character::look(const Mood& m, double side) {
  const double roll = 2.0 * random() - 1;
  const double pitch = 2.0 * random() - 1;
  const double yaw = 0.5 + 0.5 * random();
  go({m.lookDeg * 0.25 * roll, m.lookPitch + m.lookDeg * 0.3 * pitch, side * m.lookDeg * yaw, 0}, m.moveS);
}

void Character::next(const Mood& m) {
  if (acting_ && !again_) {
    acting_ = false;
    go({}, m.moveS);
    wait_ = move_ + m.pauseS * (0.6 + 0.8 * random());
    return;
  }
  if (acting_) {
    again_ = false;
    look(m, goal_[2] > 0 ? -1 : 1);
  } else {
    acting_ = true;
    const float kind = random();
    const double side = random() < 0.5f ? 1 : -1;
    if (kind < kLookShare) {
      look(m, side);
      again_ = random() < kAgain;
    } else if (kind < kLookShare + kShiftShare) {
      go({side * m.shiftDeg, 0, side * m.shiftDeg, -1}, 1.3 * m.moveS);
    } else {
      go({0, 0, 0, m.breathMm}, 1.3 * m.moveS);
    }
  }
  wait_ = move_ + 0.6 + 1.2 * random();
}

bool Character::quiet() const {
  return fade_ <= 0 && std::fabs(height_) < kSettled &&
         std::all_of(pos_.begin(), pos_.end(), [](double a) { return std::fabs(a) < kSettled; });
}

Overlay Character::step(double dtS, int mood, float amount, const Walker& walker, bool allowed) {
  const Mood& m = kMoods[mood >= 0 && mood < kMoodCount ? mood : kMoodOff];
  const bool on = allowed && amount > 0 && &m != &kMoods[kMoodOff];
  fade_ = clamp(fade_ + (on ? dtS : -dtS) / kFadeS, 0, 1);
  const double a = clamp(amount, 0, 1) * smoother(fade_);
  const double v = walker.forward(), w = walker.turnLeft(), walk = walker.walkShare();
  const double speed = std::min(1.0, std::fabs(v) + std::fabs(w));

  since_ += dtS;
  if (on && walker.standing() && m.pauseS > 0) {
    wait_ -= dtS;
    if (wait_ <= 0) next(m);
  } else {
    if (goal_ != std::array<double, 4>{}) go({}, m.moveS);
    acting_ = again_ = false;
    wait_ = 0.5 * m.pauseS;
  }
  gazeLeft_ = static_cast<float>(clamp(goal_[2] / 10, -1, 1) * fade_);
  gazeUp_ = static_cast<float>(clamp((goal_[1] + m.lookPitch) / 5, -1, 1) * fade_);
  const double u = smoother((since_ - kEyesLeadS) / move_);
  for (int i = 0; i < 4; ++i) now_[i] = start_[i] + (goal_[i] - start_[i]) * u;

  const double turn = kTwoPi * walker.phase();
  const std::array<double, 3> target = {
      a * (now_[0] - 3.0 * m.curve * w * (0.3 + 0.7 * std::fabs(v))),
      a * (now_[1] + m.postureDeg * (1 - 0.7 * walk) - 0.8 * m.curve * clamp(0.5 * walker.acceleration(), -1, 1)),
      a * (now_[2] + 4.0 * m.curve * w)};
  for (int i = 0; i < 3; ++i) {
    vel_[i] += dtS * (kSpring * kSpring * (target[i] - pos_[i]) - 2 * kDamping * kSpring * vel_[i]);
    pos_[i] += dtS * vel_[i];
  }
  height_ += clamp(a * m.postureMm - height_, -12 * dtS, 12 * dtS);
  const auto cosine = [](double r) { return std::cos(static_cast<float>(r)); };
  Overlay out;
  out.heightMm = static_cast<float>(height_ + a * (now_[3] + m.bounceMm * speed * cosine(2 * turn)));
  out.rollDeg = static_cast<float>(pos_[0] + a * m.swingDeg * walker.heading() * speed * cosine(turn));
  out.pitchDeg = static_cast<float>(pos_[1]);
  out.yawDeg = static_cast<float>(pos_[2]);
  return out;
}

}  // namespace motion
