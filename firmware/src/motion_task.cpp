#include "motion_task.h"

#include <Arduino.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>

#include <algorithm>
#include <atomic>

#include "board.h"
#include "i2c_task.h"
#include "pulse_meter.h"

namespace {

constexpr uint32_t kPeriodUs = 20000;
constexpr uint32_t kPwmHz = 50;
constexpr uint8_t kPwmBits = 14;
constexpr float kDutyPerUs = (1 << kPwmBits) / static_cast<float>(kPeriodUs);

TaskHandle_t task = nullptr;
QueueHandle_t queue = nullptr;
std::atomic<bool> estopRequested{false};
std::atomic<bool> tickDue{false};
portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
motion_task::Snapshot state{};
brain::Drive newestDrive;  // geschützt durch lock
bool driveFresh = false;
std::array<int8_t, servo::kJointCount> attachedPins;  // -1: nicht angehängt
std::array<uint8_t, servo::kJointCount> silentTicks{};
constexpr uint8_t kSilentTicks = 3;  // mehr als eine PWM-Periode

void onTick(void*) {
  tickDue = true;
  xTaskNotifyGive(task);
}

void IRAM_ATTR onBootButton() {
  estopRequested = true;
  BaseType_t woken = pdFALSE;
  vTaskNotifyGiveFromISR(task, &woken);
  portYIELD_FROM_ISR(woken);
}

// Nie mitten im Impuls abschalten: Ein abgeschnittener Impuls ist für den Servo ein Fahrbefehl zum Anschlag.
// Mit Tastgrad 0 läuft der angefangene Impuls zu Ende, danach bleibt der Pin dauerhaft LOW.
void mute(int joint) {
  if (attachedPins[joint] >= 0) ledcWrite(attachedPins[joint], 0);
}

void muteAll() {
  for (int i = 0; i < servo::kJointCount; ++i) mute(i);
}

// Gibt den alten Pin nach einem Pinwechsel frei, sobald dort sicher kein Impuls mehr läuft.
void releaseWhenSilent(int joint) {
  mute(joint);
  if (++silentTicks[joint] < kSilentTicks) return;
  ledcDetach(attachedPins[joint]);
  pinMode(attachedPins[joint], OUTPUT);
  digitalWrite(attachedPins[joint], LOW);
  attachedPins[joint] = -1;
}

bool pinInUse(int8_t pin) { return std::find(attachedPins.begin(), attachedPins.end(), pin) != attachedPins.end(); }

void write(const servo::Pulses& pulses, const servo::Calibration& calibration) {
  // Erst alle gewechselten Pins lösen, damit ein getauschter Pin frei ist.
  for (int i = 0; i < servo::kJointCount; ++i) {
    if (attachedPins[i] >= 0 && attachedPins[i] != calibration.joints[i].pin) releaseWhenSilent(i);
    else silentTicks[i] = 0;
  }
  for (int i = 0; i < servo::kJointCount; ++i) {
    const int8_t pin = calibration.joints[i].pin;
    if (attachedPins[i] >= 0 && attachedPins[i] != pin) continue;  // alter Pin läuft noch aus
    if (pulses[i] <= 0) {
      mute(i);
      continue;
    }
    if (attachedPins[i] < 0) {
      if (pinInUse(pin) || !ledcAttachChannel(pin, kPwmHz, kPwmBits, i)) continue;
      attachedPins[i] = pin;
    }
    ledcWrite(pin, lroundf(pulses[i] * kDutyPerUs));
  }
}

servo::LiftCalibrator liftCalibrator;

bool execute(brain::Brain& b, servo::Controller& c, const motion_task::Command& command, bool imuFound) {
  using Type = motion_task::CommandType;
  if (liftCalibrator.state() == servo::LiftCalibrator::State::Running)  // dann gehen nur noch Abbrechen und Freigeben
    if (command.type != Type::PowerOff && command.type != Type::ClearEstop) return false;
  switch (command.type) {
    case Type::PowerOn: return b.powerOn(c, false);
    case Type::DryRun: return b.powerOn(c, true);
    case Type::PowerOff: b.powerOff(c); return true;
    case Type::SetStyle: b.setStyle(command.style); return true;
    case Type::SetLevel: b.setLevel(command.up); return true;
    case Type::ClearEstop: return c.clearEstop();
    case Type::BeginCalibration: return c.beginCalibration();
    case Type::MoveJoint: return c.calibrationMoveJoint(command.joint, command.value);
    case Type::MoveAll: return c.calibrationMoveAll(command.value, command.liftDeg);
    case Type::AutoLift: return liftCalibrator.start(c, imuFound);
    case Type::AllToMount: return c.calibrationAllToMount();
    case Type::PlayGesture: return b.playGesture(command.gesture);
    case Type::SetCalibration: c.setCalibration(command.calibration); return true;
  }
  return false;
}

void run(void* argument) {
  auto& controller = *static_cast<servo::Controller*>(argument);
  static motion_task::Command command;
  brain::Brain brain;
  brain::Drive lastDrive;
  esp_task_wdt_add(nullptr);
  uint32_t lastUs = micros();
  esp_timer_handle_t timer;
  esp_timer_create_args_t timerArgs{};
  timerArgs.callback = onTick;
  timerArgs.name = "motion";
  ESP_ERROR_CHECK(esp_timer_create(&timerArgs, &timer));
  ESP_ERROR_CHECK(esp_timer_start_periodic(timer, kPeriodUs));

  for (;;) {
    // Bis zum nächsten Takt warten. Ein NOT-HALT weckt sofort und schaltet die PWM hier ab (ein laufender Impuls endet noch, höchstens 2,5 ms).
    for (;;) {
      if (estopRequested.exchange(false)) {
        controller.estop();
        muteAll();
      }
      if (tickDue.exchange(false)) break;
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
    const uint32_t startUs = micros();
    const uint32_t jitterUs = abs(static_cast<int32_t>(startUs - lastUs - kPeriodUs));

    uint32_t rejected = 0;
    while (xQueueReceive(queue, &command, 0)) rejected += !execute(brain, controller, command, i2c_task::snapshot().imuFound);
    portENTER_CRITICAL(&lock);
    const bool fresh = driveFresh;
    driveFresh = false;
    if (fresh) lastDrive = newestDrive;
    portEXIT_CRITICAL(&lock);
    if (fresh) brain.setDrive(lastDrive);
    const auto sensors = i2c_task::snapshot();
    const float dtS = (startUs - lastUs) * 1e-6f;
    brain.step(controller, dtS, sensors.imuFound ? &sensors.up : nullptr);
    liftCalibrator.step(controller, dtS, sensors.imuFound ? &sensors.up : nullptr);
    const servo::Pulses pulses = controller.step(dtS);
    lastUs = startUs;
    if (!estopRequested) write(pulses, controller.calibration());
    pulse_meter::arm();

    const uint32_t stepUs = micros() - startUs;
    portENTER_CRITICAL(&lock);
    state.mode = controller.mode();
    state.state = brain.state();
    state.dryRun = controller.dryRun();
    state.stateTimeS = brain.stateTimeS();
    state.gesture = brain.gesture();
    state.gestureTimeS = brain.gestureTimeS();
    state.drive = brain.command();
    state.style = brain.style();
    state.gazeLeft = brain.gazeLeft();
    state.gazeUp = brain.gazeUp();
    state.level = brain.level();
    state.pose = controller.pose();
    state.pulsesUs = pulses;
    state.calibration = controller.calibration();
    state.autoLift = liftCalibrator.state();
    state.autoLiftLeg = liftCalibrator.leg();
    state.autoLiftMessage = liftCalibrator.message();
    state.rejectedCommands += rejected;
    state.worstStepUs = max(state.worstStepUs, stepUs);
    state.worstJitterUs = max(state.worstJitterUs, jitterUs);
    portEXIT_CRITICAL(&lock);
    esp_task_wdt_reset();
  }
}

}  // namespace

namespace motion_task {

void begin(const servo::Calibration& calibration, const motion::Pose& lastPose) {
  static servo::Controller controller(calibration, lastPose);
  attachedPins.fill(-1);
  if (calibration.problem().empty()) {
    for (const auto& joint : calibration.joints) {
      pinMode(joint.pin, OUTPUT);
      digitalWrite(joint.pin, LOW);
    }
  }
  state.mode = controller.mode();
  state.gesture = -1;
  state.autoLiftLeg = -1;
  state.autoLiftMessage = "";
  state.pose = controller.pose();
  state.calibration = calibration;
  queue = xQueueCreate(8, sizeof(Command));
  xTaskCreatePinnedToCore(run, "motion", 6144, &controller, 10, &task, 1);
  pinMode(board::kPins.bootButton, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(board::kPins.bootButton), onBootButton, FALLING);
}

bool send(const Command& command) { return xQueueSend(queue, &command, pdMS_TO_TICKS(50)) == pdTRUE; }

void setDrive(const brain::Drive& drive) {
  portENTER_CRITICAL(&lock);
  newestDrive = drive;
  driveFresh = true;
  portEXIT_CRITICAL(&lock);
}

void estop() {
  estopRequested = true;
  xTaskNotifyGive(task);
}

Snapshot snapshot(bool resetWorst) {
  portENTER_CRITICAL(&lock);
  const Snapshot copy = state;
  if (resetWorst) state.worstStepUs = state.worstJitterUs = 0;
  portEXIT_CRITICAL(&lock);
  return copy;
}

}  // namespace motion_task
