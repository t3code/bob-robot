// Zustände und Fahrbefehle: Aufwachen, Stehen, Laufen, Hinlegen, Sturz. Reines C++, läuft im Bewegungs-Task.
#pragma once
#include "attitude.h"
#include "controller.h"
#include "gestures.h"
#include "motion.h"

namespace brain {

constexpr float kDefaultPeriodS = 1.4f;  // darunter bräuchte die Hüfte mehr als 300 Grad/s
constexpr float kKidsPeriodS = 2.2f;     // KIDS-Sperre: ruhig und fest
constexpr float kMinPeriodS = 1.2f, kMaxPeriodS = 2.5f;
constexpr float kDriveTimeoutS = 0.4f;  // Totmann
constexpr float kFallenTiltDeg = 60, kUprightTiltDeg = 30;
constexpr float kFallenAfterS = 0.3f, kUprightAfterS = 1.0f;

enum class State : uint8_t { Rest, Waking, Active, Sleeping, Fallen };
const char* stateName(State state);

struct Drive {
  float forward = 0, turnLeft = 0;  // -1..1
  float roll = 0, pitch = 0;        // -1..1, Körperneigung im Stand
  float height = 0;                 // -1..1, 0 = normaler Stand
};

class Brain {
 public:
  bool powerOn(servo::Controller& controller, bool dryRun);
  void powerOff(servo::Controller& controller);
  void setDrive(const Drive& drive);
  // Nur im Stand (AKTIV). Läuft BOB gerade aus, wartet die Geste. Joystick oder AUS brechen sie weich ab.
  bool playGesture(int index);
  void setPeriod(float periodS);
  void setLevel(const sense::Vec3f& up) { level_ = up; }  // Nulllage auf ebenem Boden

  // Vor controller.step() aufrufen. up == nullptr: kein Lagesensor.
  void step(servo::Controller& controller, float dtS, const sense::Vec3f* up);

  State state() const { return state_; }
  float periodS() const { return periodS_; }
  const sense::Vec3f& level() const { return level_; }
  bool walking() const { return walkBlend_ > 0; }
  float stateTimeS() const { return stateTimeS_; }
  int gesture() const { return state_ == State::Active && gestureRunning_ ? gesture_ : -1; }
  float gestureTimeS() const { return gestureTimeS_; }
  Drive command() const { return driveAgeS_ > kDriveTimeoutS ? Drive{} : wanted_; }  // null, wenn der Totmann greift

 private:
  void checkFall(servo::Controller& controller, float dtS, const sense::Vec3f* up);
  motion::Pose activePose(float dtS);
  motion::Pose withGesture(const motion::Pose& stand, float dtS);
  bool still() const;

  State state_ = State::Rest;
  sense::Vec3f level_{0, 0, 1};
  motion::Pose startPose_{};
  Drive wanted_, smooth_;
  float driveAgeS_ = 1e6f;
  float stateTimeS_ = 0;
  float tiltTimeS_ = 0;
  float gaitTimeS_ = 0;
  float periodS_ = kDefaultPeriodS;
  float walkBlend_ = 0;
  float sinceWalkS_ = 1e6f;
  bool offPending_ = false;
  int gesture_ = -1;  // wartet oder läuft
  bool gestureRunning_ = false, gestureAborting_ = false;
  float gestureTimeS_ = 0;
  float gestureBlend_ = 0;
};

}  // namespace brain
