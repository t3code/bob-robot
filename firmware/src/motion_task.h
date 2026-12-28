// 50-Hz-Bewegungs-Task, einziger Besitzer der Servos. Befehle über Queue, NOT-HALT direkt.
#pragma once
#include "brain.h"
#include "controller.h"

namespace motion_task {

enum class CommandType : uint8_t {
  PowerOn, DryRun, PowerOff, SetStyle, SetKids, SetLevel, ClearEstop, BeginCalibration, MoveJoint, AllToMount, SetCalibration, PlayGesture
};

struct Command {
  CommandType type;
  int joint = -1;
  int gesture = -1;
  float value = 0;  // Winkel in Grad, bei SetKids 0 oder 1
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
  uint32_t rejectedCommands;
  uint32_t worstStepUs, worstJitterUs;  // seit der letzten Abfrage mit resetWorst
};

void begin(const servo::Calibration& calibration, const motion::Pose& lastPose);
bool send(const Command& command);
void setDrive(const brain::Drive& drive);  // blockiert nie, nur der neueste Wert zählt
void estop();  // aus jedem Task
Snapshot snapshot(bool resetWorst = false);

}  // namespace motion_task
