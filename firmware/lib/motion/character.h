// Charakter-Ebene: innehalten und eine kleine Sache machen, in die Kurve legen, Nachschwingen. Portierung von sim/character.py.
// Gibt nur eine kleine Haltung für den Walker und einen Blick für die Augen aus.
#pragma once
#include <cstdint>

#include "walker.h"

namespace motion {

struct Mood {
  const char* id;
  float pauseS, lookDeg, lookPitch, moveS, shiftDeg, breathMm, postureMm, postureDeg, curve, bounceMm, swingDeg, speed;
};
enum MoodIndex : uint8_t { kMoodOff, kMoodCalm, kMoodCurious, kMoodHappy, kMoodShy, kMoodCount };
extern const std::array<Mood, kMoodCount> kMoods;
int moodIndex(const char* id);  // -1: unbekannt

class Character {
 public:
  explicit Character(uint32_t seed = 1) : rng_(seed ? seed : 1) {}
  // walker: Stand nach dem letzten Takt. allowed false (Geste, Hinlegen): die Ebene blendet sich aus.
  Overlay step(double dtS, int mood, float amount, const Walker& walker, bool allowed = true);
  bool quiet() const;
  float gazeLeft() const { return gazeLeft_; }  // -1..1
  float gazeUp() const { return gazeUp_; }

 private:
  float random();  // 0..1
  void go(const std::array<double, 4>& goal, double moveS);
  void look(const Mood& m, double side);
  void next(const Mood& m);  // wechselt zwischen Innehalten und einer kleinen Sache

  uint32_t rng_;
  double fade_ = 0, height_ = 0, wait_ = 2, since_ = 0, move_ = 1;
  bool acting_ = false, again_ = false;
  std::array<double, 3> pos_{}, vel_{};  // Roll, Nick, Gier
  std::array<double, 4> goal_{}, start_{}, now_{};  // Roll, Nick, Gier, Höhe: dahin will er, von dort fährt er los, so weit ist er
  float gazeLeft_ = 0, gazeUp_ = 0;
};

}  // namespace motion
