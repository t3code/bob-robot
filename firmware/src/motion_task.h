// 50-Hz-Bewegungs-Task, einziger Besitzer der Servos. Befehle über Queue, NOT-HALT direkt.
#pragma once
#include "brain.h"
#include "controller.h"
#include "lift_calibrator.h"

namespace motion_task {

enum class CommandType : uint8_t {
  PowerOn, DryRun, PowerOff, SetStyle, SetLevel, ClearEstop, BeginCalibration, MoveJoint, MoveAll, AutoLift, AllToMount, SetCalibration, PlayGesture
};

struct Command {
  CommandType type;
  int joint = -1;
  int gesture = -1;
  float value = 0;  // Winkel in Grad, bei MoveAll die Hüften
  float liftDeg = 0;  // nur MoveAll
  brain::Style style{};
  sense::Vec3f up{};
  servo::Calibration calibration{};
};

struct Snapshot {
  servo::Mode mode;
  brain::State state;
  bool dryRun;
  float stateTimeS;
  int gesture;  // -1: keine
  float gestureTimeS;
  brain::Drive drive;  // letzter Befehl, null sobald der Totmann greift
  brain::Style style;
  float gazeLeft, gazeUp;
  sense::Vec3f level;
  motion::Pose pose;
  servo::Pulses pulsesUs;
  servo::Calibration calibration;
  servo::LiftCalibrator::State autoLift;
  int autoLiftLeg;  // -1: keines
  const char* autoLiftMessage;
  uint32_t rejectedCommands;
  uint32_t worstStepUs, worstJitterUs;  // seit der letzten Abfrage mit resetWorst
};

void begin(const servo::Calibration& calibration, const motion::Pose& lastPose);
bool send(const Command& command);
void setDrive(const brain::Drive& drive);  // blockiert nie, nur der neueste Wert zählt
void estop();  // aus jedem Task
Snapshot snapshot(bool resetWorst = false);

}  // namespace motion_task
