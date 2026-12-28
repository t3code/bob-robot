#include "face.h"

#include <cmath>

namespace brain {
namespace {

using E = eyes::Expression;
constexpr float kEyesLeadS = 0.15f;  // der Blick eilt der Bewegung voraus

// Aufwachen: verschlafen, ein Auge nach dem anderen, Aufstehen, Hula, Zwinkerer.
eyes::Face waking(float tS) {
  if (tS < 0.35f) return {E::Sleeping, 0, 0};
  if (tS < 0.8f) return {E::Tired, 0, 0.3f};
  if (tS < 1.15f) return {E::WinkRight, 0, 0};
  if (tS < 1.9f) return {E::Surprised, 0, -0.3f};
  const float angle = 2 * 3.14159265f * (tS - 1.9f + kEyesLeadS) / motion::kHulaDurationS;
  return {E::Happy, -0.6f * std::sin(angle), -0.4f * std::cos(angle)};
}

eyes::Face sleeping(float tS) {
  if (tS < 0.4f) return {E::Neutral, 0, -0.4f};  // Seufzer
  return tS < 1.5f ? eyes::Face{E::Tired, 0, 0.5f} : eyes::Face{E::Sleeping, 0, 0};
}

eyes::Face stateFace(const FaceInput& in) {
  if (in.mode == servo::Mode::Estop) return {E::Sad, 0, 0.3f};
  if (in.mode == servo::Mode::Calibration) return {E::Loading, 0, 0};
  switch (in.state) {
    case State::Waking: return waking(in.stateTimeS);
    case State::Sleeping: return sleeping(in.stateTimeS);
    case State::Rest: return in.touching ? eyes::Face{E::Tired, 0, 0} : eyes::Face{E::Sleeping, 0, 0};
    default: break;
  }
  if (in.stateTimeS < 0.5f) return {E::WinkLeft, 0, 0};
  // Der Befehl vom Joystick ist schon da, bevor die Beine weich anlaufen: So schauen die Augen zuerst.
  const auto unit = [](float v) { return std::fmax(-1.0f, std::fmin(1.0f, v)); };
  return {in.mood == motion::kMoodHappy ? E::Happy : E::Neutral, unit(in.drive.turnLeft + in.drive.yaw + in.moodLeft),
          unit(-in.drive.pitch * 0.8f - std::fmin(in.drive.forward, 0.0f) * 0.3f - in.moodUp)};
}

}  // namespace

eyes::Face faceFor(const FaceInput& in) {
  if (in.state == State::Fallen) return {E::Crossed, 0, 0};
  if (in.gesture >= 0 && in.gesture < kGestureCount) {
    const GestureKey& key = gestureKeyAt(kGestures[in.gesture], in.gestureTimeS + kEyesLeadS);
    // Links vom Roboter ist im Bild rechts, weil man ihm ins Gesicht schaut.
    return {key.expression, key.lookLeftPercent * 0.01f, -key.lookUpPercent * 0.01f};
  }
  eyes::Face face = stateFace(in);
  if (in.chosen && in.mode != servo::Mode::Estop) face.expression = in.chosenExpression;
  if (in.looking) {
    face.gazeX = in.lookX;
    face.gazeY = in.lookY;
  } else if (in.touching) {
    face.gazeX = in.touchX;
    face.gazeY = in.touchY;
  }
  return face;
}

}  // namespace brain
