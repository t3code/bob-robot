// Findet den Nullpunkt der vier Heber mit dem Lagesensor.
// BOB liegt ohne TPU-Sohlen flach auf dem Tisch. Ein Bein nach dem anderen drückt langsam nach unten,
// bis der Körper kippt. Aus Winkel und Neigung folgt, wo der Fuß den Tisch berührt hat.
#pragma once
#include <array>

#include "attitude.h"
#include "controller.h"

namespace servo {

// Unterseite (Hüftarme) 15,1 mm und Fuß ohne Sohle 14,8 mm unter dem Knie, Oberschenkel 48 mm: asin(0,3 / 48)
constexpr float kContactLiftDeg = 0.36f;
// So weit werden die Heber vorher zusätzlich angehoben, damit kein Fuß schon am Anfang aufliegt.
constexpr float kLiftSearchMarginDeg = 4;

class LiftCalibrator {
 public:
  enum class State : uint8_t { Idle, Running, Done, Failed };

  bool start(Controller& controller, bool imuFound);
  void step(Controller& controller, float dtS, const sense::Vec3f* up);  // jeden Takt, vor controller.step()

  State state() const { return state_; }
  int leg() const { return leg_; }  // bei Running und Failed das Bein, -1: keines
  const char* message() const { return message_; }

 private:
  enum class Phase : uint8_t { Baseline, Sweep, Landing };
  struct Point { float liftDeg, tiltDeg; };

  void moveTo(Controller& controller, float liftDeg, float settleS);
  void finishLeg(Controller& controller);
  void fail(Controller& controller, const char* message);
  void land(Controller& controller, const Calibration& calibration, State state, const char* message);

  State state_ = State::Idle;
  Phase phase_ = Phase::Baseline;
  const char* message_ = "";
  int leg_ = -1;
  float waitS_ = 0, averageS_ = 0, liftDeg_ = 0;
  sense::Vec3f sum_, baseline_, firstBaseline_;
  Calibration original_, landing_;
  State landingState_ = State::Idle;
  std::array<float, motion::kLegCount> foundTrimDeg_{};
  std::array<Point, 64> points_{};
  int pointCount_ = 0;
};

}  // namespace servo
