// Laufkern mit Fußplanung. Portierung von sim/walker.py, reines C++ ohne Arduino und ohne Heap.
//
// Der Standfuß läuft gleichmäßig unter dem Körper durch, der Schwungfuß landet dort, wo er für das momentane Tempo
// hingehört. Anfahren, Anhalten und Kurven entstehen daraus von selbst.
#pragma once
#include "motion.h"

namespace motion {

// Reihenfolge und Bedeutung wie PARAMS in sim/walker.py. Werte kommen aus gaits_data.cpp.
struct WalkParams {
  float periodS = 0.9f, slow = 0.25f, duty = 0.62f, relax = 0, lag = 0;
  float strokeMm = 44, raiseMm = 8, peak = 0.45f, even = 0, retract = 0.6f;
  float centerDeg = 12, rakeMm = 0, heightDeg = 40;
  float bobMm = 0, swayDeg = 0, swayPhase = 0, nodDeg = 0, nodPhase = 0;
  float startS = 0.6f, stopS = 0.45f, leanDeg = 1.5f;
};
constexpr int kWalkParamCount = sizeof(WalkParams) / sizeof(float);

// Legt sich nur über die Haltung, die Schritte bleiben gleich.
struct Overlay {
  float heightMm = 0, rollDeg = 0, pitchDeg = 0, yawDeg = 0;
};

class Walker {
 public:
  Walker() { reset(); }
  explicit Walker(const WalkParams& params) : params_(params), goal_(params) { reset(); }
  void reset();                                               // steht, Füße unter den Hüften
  void change(const WalkParams& params) { goal_ = params; }  // auch mitten im Laufen, die Werte gleiten hinüber

  // Ein Takt. forward, turnLeft: -1..1. raiseDeg: Körperhöhe als lift gegenüber dem normalen Stand.
  Pose step(double dtS, float forward, float turnLeft, float raiseDeg = 0, const Overlay& overlay = {});

  bool standing() const { return walk_ <= 0 && !stepping_; }
  float forward() const { return static_cast<float>(v_.soft); }
  float turnLeft() const { return static_cast<float>(w_.soft); }
  float acceleration() const { return static_cast<float>(accel_); }  // Tempo je s
  float walkShare() const { return static_cast<float>(walk_); }      // 0 Stand, 1 Laufhaltung
  float heading() const { return static_cast<float>(heading_); }     // 1 vorwärts, -1 rückwärts
  float phase() const { return static_cast<float>(phase_); }

 private:
  // Zustände in double: sonst kippt durch Rundung der Wechsel Stand/Schwung einen Takt früher oder später als im Vorbild.
  struct Ramp {
    double raw = 0, soft = 0;
  };
  void ramp(Ramp& ramp, double goal, double dtS) const;

  WalkParams params_, goal_;
  Ramp v_, w_;
  double phase_ = 0, accel_ = 0, walk_ = 0, heading_ = 0;
  bool stepping_ = false;
  std::array<double, kLegCount> footMm_{}, startMm_{}, liftMm_{};  // Fuß ab Hüftachse, vorn positiv
  std::array<bool, kLegCount> swinging_{};
};

}  // namespace motion
