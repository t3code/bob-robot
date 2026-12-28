// Zustände und Fahrbefehle: Aufwachen, Stehen, Laufen, Hinlegen, Sturz. Reines C++, läuft im Bewegungs-Task.
#pragma once
#include "attitude.h"
#include "character.h"
#include "controller.h"
#include "gaits.h"
#include "gestures.h"
#include "motion.h"

namespace brain {

constexpr float kMinSpeed = 0.3f;   // langsamster Wert des Tempo-Reglers
constexpr float kKidsSpeed = 0.6f;  // KIDS-Sperre: erste Gangart, ruhig und fest
constexpr float kDriveTimeoutS = 0.4f;  // Totmann
constexpr float kFallenTiltDeg = 60, kUprightTiltDeg = 30;
constexpr float kFallenAfterS = 0.3f, kUprightAfterS = 1.0f;

enum class State : uint8_t { Rest, Waking, Active, Sleeping, Fallen };
const char* stateName(State state);

struct Drive {
  float forward = 0, turnLeft = 0;  // -1..1
  float roll = 0, pitch = 0;        // -1..1, Körperneigung im Stand
  float height = 0;                 // -1..1, 0 = normaler Stand
  float yaw = 0;                    // -1..1, Körper dreht nach links, die Füße bleiben stehen
};

// Wie BOB sich bewegt. Am Handy einstellbar.
struct Style {
  int gait = 0;                     // Index in motion::kGaits
  int mood = motion::kMoodCalm;     // Index in motion::kMoods
  float amount = 1;                 // 0..1, wie stark sich der Charakter zeigt
  float speed = 1;                  // kMinSpeed..1
};
Style checked(const Style& style);  // alles in gültige Grenzen

class Brain {
 public:
  bool powerOn(servo::Controller& controller, bool dryRun);
  void powerOff(servo::Controller& controller);
  void setDrive(const Drive& drive);
  // Nur im Stand (AKTIV). Läuft BOB gerade aus, wartet die Geste. Joystick oder AUS brechen sie weich ab.
  bool playGesture(int index);
  void setStyle(const Style& style);
  void setKids(bool on);
  void setLevel(const sense::Vec3f& up) { level_ = up; }  // Nulllage auf ebenem Boden

  // Vor controller.step() aufrufen. up == nullptr: kein Lagesensor.
  void step(servo::Controller& controller, float dtS, const sense::Vec3f* up);

  State state() const { return state_; }
  const Style& style() const { return style_; }  // was eingestellt ist, auch wenn KIDS es gerade übergeht
  float gazeLeft() const { return character_.gazeLeft(); }
  float gazeUp() const { return character_.gazeUp(); }
  const sense::Vec3f& level() const { return level_; }
  bool walking() const { return !walker_.standing(); }
  float stateTimeS() const { return stateTimeS_; }
  int gesture() const { return state_ == State::Active && gestureRunning_ ? gesture_ : -1; }
  float gestureTimeS() const { return gestureTimeS_; }
  Drive command() const { return driveAgeS_ > kDriveTimeoutS ? Drive{} : wanted_; }  // null, wenn der Totmann greift

 private:
  void checkFall(servo::Controller& controller, float dtS, const sense::Vec3f* up);
  motion::Pose activePose(float dtS);
  motion::Pose withGesture(const motion::Pose& stand, float dtS);
  bool still() const;
  Style effective() const;

  State state_ = State::Rest;
  sense::Vec3f level_{0, 0, 1};
  motion::Pose startPose_{};
  Drive wanted_, smooth_;
  float driveAgeS_ = 1e6f;
  float stateTimeS_ = 0;
  float tiltTimeS_ = 0;
  Style style_;
  bool kids_ = false;
  motion::Walker walker_{motion::kGaits[0].params};
  motion::Character character_;
  bool offPending_ = false;
  int gesture_ = -1;  // wartet oder läuft
  bool gestureRunning_ = false, gestureAborting_ = false;
  float gestureTimeS_ = 0;
  float gestureBlend_ = 0;
};

}  // namespace brain
