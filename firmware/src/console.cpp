#include "console.h"

#include <Arduino.h>
#include <esp_system.h>

#include "board.h"
#include "cockpit.h"
#include "i2c_task.h"
#include "motion_task.h"
#include "net_task.h"
#include "pulse_meter.h"
#include "storage.h"

namespace {

using motion_task::Command;
using motion_task::CommandType;

constexpr size_t kMaxLine = 1500;  // reicht für eine Kalibrierung als JSON

constexpr const char* kHelp =
    "status            Messwerte und Zustand\n"
    "servos            Winkel, Pulse und Kalibrierung je Gelenk\n"
    "stop              NOT-HALT (auch BOOT-Taste und Display)\n"
    "reset             NOT-HALT freigeben\n"
    "on | off          aufwachen (nur kalibriert) | hinlegen und Servos aus\n"
    "dry               Trockenlauf: wie on, aber alle Servos bleiben stromlos\n"
    "walk <vor> <links> <s>          fahren, Werte -1..1\n"
    "tilt <roll> <nick> <hoehe> <s>  Koerper neigen, Werte -1..1\n"
    "style <gang> <charakter> [staerke] [tempo]   z. B. style brisk happy 1 0.8\n"
    "gesture <name>    Geste im Stand, ohne Namen: Liste\n"
    "eyes <name>       Augen-Ausdruck, ohne Namen: Liste, auto = selbst\n"
    "eyeraise <0-10>   Augen im Fenster hoeher setzen, ab Werk 5\n"
    "page <0-2> | shot   Display: 0 Status, 1 Mehr, 2 Systemcheck | Bildschirmfoto (tools/screenshot.py)\n"
    "tap <x> <y> [ms] | swipe <x0> <y0> <x1> <y1> <ms>   Finger nachahmen\n"
    "scan              I2C-Bus absuchen (nur in RUHE)\n"
    "touch             Einstellungen des Touch-Chips\n"
    "webtest           eigene Webseite abrufen\n"
    "level             Nulllage speichern (Roboter steht eben)\n"
    "--- Kalibrierung, Roboter aufgebockt, Fuesse frei ---\n"
    "cal start         beginnen (vorher off)\n"
    "cal mid           alle Servos in Mitte (1500 us), Hebel aufstecken\n"
    "j <gelenk> <grad> ein Gelenk langsam bewegen, z. B. j lf.hip 25\n"
    "cal auto          Heber selbst einstellen, BOB liegt ohne Sohlen flach auf dem Tisch\n"
    "all <huefte> <heben>  alle Beine gleich langsam bewegen, z. B. all 15 20\n"
    "cal pin|dir|trim|scale <gelenk> <wert>\n"
    "cal ok <gelenk>   Gelenk bestaetigen\n"
    "cal save | cal export | cal import <json> | cal default\n";

int jointIndex(const char* name) {
  for (int i = 0; i < servo::kJointCount; ++i)
    if (name && strcmp(name, servo::kJointNames[i]) == 0) return i;
  return -1;
}

// Wiederholt den Fahrbefehl für die gewünschte Dauer, sonst greift der Totmann.
brain::Drive drive;
uint32_t driveUntilMs = 0;

void startDrive(const brain::Drive& d, float seconds) {
  drive = d;
  driveUntilMs = millis() + static_cast<uint32_t>(constrain(seconds, 0.1f, 30.0f) * 1000);
}

void repeatDrive() {
  static uint32_t lastMs = 0;
  if (!driveUntilMs || millis() - lastMs < 100) return;
  lastMs = millis();
  if (static_cast<int32_t>(millis() - driveUntilMs) < 0) {
    motion_task::setDrive(drive);
  } else {
    driveUntilMs = 0;
    motion_task::setDrive({});
  }
}

float nextFloat(char** save, float fallback) {
  const char* word = strtok_r(nullptr, " ", save);
  return word ? atof(word) : fallback;
}

void send(CommandType type) {
  Command c;
  c.type = type;
  motion_task::send(c);
}

void printStatus() {
  static uint32_t lastMs = 0;
  static i2c_task::Snapshot last{};
  const uint32_t nowMs = millis();
  const float perSecond = 1000.0f / max<uint32_t>(1, nowMs - lastMs);
  const auto s = i2c_task::snapshot(true);
  const auto m = motion_task::snapshot(true);
  const auto display = cockpit::stats();
  Serial.printf("V%d.%d | Laufzeit %lu s | Reset %d | Heap %u kB | PSRAM %u kB | Display %s, USB-Host %s, %.1f fps, laengstes Bild %.1f ms, Modell %.1f ms\n", BOARD_REV / 10,
                BOARD_REV % 10, static_cast<unsigned long>(nowMs / 1000), static_cast<int>(esp_reset_reason()),
                static_cast<unsigned>(ESP.getFreeHeap() >> 10), static_cast<unsigned>(ESP.getFreePsram() >> 10),
                display.light, HWCDC::isPlugged() ? "ja" : "nein", display.fps, display.worstFrameUs / 1000.0f, display.modelUs / 1000.0f);
  Serial.printf("IMU %s %.1f Hz, Fehler %lu, groesster Abstand %.1f ms | OLED %s, Fehler %lu\n", s.imuFound ? "ok" : "FEHLT",
                (s.imuReads - last.imuReads) * perSecond, static_cast<unsigned long>(s.imuErrors),
                s.worstImuGapUs / 1000.0f, s.oledFound ? "ok" : "FEHLT", static_cast<unsigned long>(s.oledErrors));
  Serial.printf("Touch %s, Beruehrungen %lu (davon sehr kurz %lu), gelesen %lu, ohne Antwort %lu, zuletzt %d/%d | R %+.1f P %+.1f\n", s.touchFound ? "ok" : "FEHLT",
                static_cast<unsigned long>(s.touchDowns), static_cast<unsigned long>(display.shortTaps),
                static_cast<unsigned long>(s.touchReads), static_cast<unsigned long>(s.touchNoReply), s.touchXPx,
                s.touchYPx, s.rollDeg, s.pitchDeg);
  Serial.printf("Zustand %s%s | Servos %s | kalibriert %s | Takt-Abweichung max %lu us, Rechenzeit max %lu us | abgelehnt %lu\n",
                brain::stateName(m.state), m.dryRun ? " (TROCKENLAUF)" : "", servo::modeName(m.mode),
                m.calibration.complete() ? "ja" : "nein",
                static_cast<unsigned long>(m.worstJitterUs), static_cast<unsigned long>(m.worstStepUs),
                static_cast<unsigned long>(m.rejectedCommands));
  const auto w = net_task::info();
  Serial.printf("WLAN %s %s, %s, verbundene Handys %d\n", w.ssid, w.running ? "ok" : "FEHLT", w.address, w.clients);
  last = s;
  lastMs = nowMs;
}

void printServos() {
  const auto m = motion_task::snapshot();
  Serial.printf("Servos %s\n", servo::modeName(m.mode));
  for (int i = 0; i < servo::kJointCount; ++i) {
    const auto& c = m.calibration.joints[i];
    // Den Puls aus der Hardware zurücklesen statt nur den Sollwert zu zeigen.
    const float actualUs = m.pulsesUs[i] > 0 ? ledcRead(c.pin) * 20000.0f / 16384 : 0;
    Serial.printf("%-8s IO%-2d %+6.1f Grad  soll %6.0f us  ist %6.0f us  Richtung %+d  Null %+5.1f  %.2f us/Grad  %s\n",
                  servo::kJointNames[i], c.pin, servo::jointAngle(m.pose, i), m.pulsesUs[i], actualUs, c.direction,
                  c.trimDeg, c.usPerDeg, c.confirmed ? "bestaetigt" : "offen");
  }
}

void calibrationCommand(const char* sub, char* rest) {
  auto calibration = motion_task::snapshot().calibration;
  if (!sub) return void(Serial.print(kHelp));
  if (!strcmp(sub, "start")) return send(CommandType::BeginCalibration);
  if (!strcmp(sub, "auto")) return send(CommandType::AutoLift);
  if (!strcmp(sub, "mid")) return send(CommandType::AllToMount);
  if (!strcmp(sub, "export")) return void(Serial.println(calibration.toJson().c_str()));
  if (!strcmp(sub, "save")) {
    const std::string problem = calibration.problem();
    if (!problem.empty()) return void(Serial.printf("Nicht gespeichert: %s\n", problem.c_str()));
    Serial.println(!storage::saveCalibration(calibration) ? "Speichern fehlgeschlagen"
                   : calibration.complete()               ? "Gespeichert, Laufen ist freigegeben"
                                                          : "Gespeichert, es sind noch Gelenke offen");
    return;
  }
  if (!strcmp(sub, "import") || !strcmp(sub, "default")) {
    std::string error;
    if (!strcmp(sub, "default")) {
      calibration = servo::defaultCalibration(board::kDefaultServoPins);
    } else if (!servo::Calibration::fromJson(rest ? rest : "", calibration, error)) {
      return void(Serial.printf("Abgelehnt: %s\n", error.c_str()));
    }
  } else {
    char* save = nullptr;
    const int joint = jointIndex(strtok_r(rest, " ", &save));
    const char* value = strtok_r(nullptr, " ", &save);
    if (joint < 0) return void(Serial.println("Unbekanntes Gelenk (lf|rf|lr|rr .hip|.lift)"));
    if (!value && strcmp(sub, "ok")) return void(Serial.println("Wert fehlt"));
    std::string error;
    if (!servo::editCalibration(calibration, joint, sub, value ? atof(value) : 0, error))
      return void(Serial.printf("Abgelehnt: %s\n", error.c_str()));
  }
  Command command;
  command.type = CommandType::SetCalibration;
  command.calibration = calibration;
  motion_task::send(command);
  Serial.println("Uebernommen, noch nicht gespeichert (cal save)");
}

void handle(char* line) {
  char* save = nullptr;
  const char* word = strtok_r(line, " ", &save);
  if (!word) return;
  if (!strcmp(word, "stop")) {
    driveUntilMs = 0;
    return motion_task::estop();
  }
  if (!strcmp(word, "status")) return printStatus();
  if (!strcmp(word, "scan")) {
    if (motion_task::snapshot().state != brain::State::Rest) return void(Serial.println("nur in RUHE"));
    return i2c_task::requestScan();
  }
  if (!strcmp(word, "touch")) return i2c_task::requestTouchInfo();
  if (!strcmp(word, "webtest")) return net_task::selfTest();
  if (!strcmp(word, "servos")) return printServos();
  if (!strcmp(word, "pulses")) {
    static bool measuring = false;
    measuring = !measuring;
    return measuring ? pulse_meter::start(motion_task::snapshot().calibration) : pulse_meter::report();
  }
  if (!strcmp(word, "reset")) return send(CommandType::ClearEstop);
  if (!strcmp(word, "on")) return send(CommandType::PowerOn);
  if (!strcmp(word, "dry")) return send(CommandType::DryRun);
  if (!strcmp(word, "off")) return send(CommandType::PowerOff);
  if (!strcmp(word, "cal")) {
    const char* sub = strtok_r(nullptr, " ", &save);
    return calibrationCommand(sub, save);
  }
  if (!strcmp(word, "walk")) {
    brain::Drive d;
    d.forward = nextFloat(&save, 1);
    d.turnLeft = nextFloat(&save, 0);
    return startDrive(d, nextFloat(&save, 3));
  }
  if (!strcmp(word, "tilt")) {
    brain::Drive d;
    d.roll = nextFloat(&save, 0);
    d.pitch = nextFloat(&save, 0);
    d.height = nextFloat(&save, 0);
    return startDrive(d, nextFloat(&save, 3));
  }
  if (!strcmp(word, "style")) {
    Command c;
    c.type = CommandType::SetStyle;
    c.style = motion_task::snapshot().style;
    const char *gait = strtok_r(nullptr, " ", &save), *mood = strtok_r(nullptr, " ", &save);
    if (gait) c.style.gait = motion::gaitIndex(gait);
    if (mood) c.style.mood = motion::moodIndex(mood);
    c.style.amount = nextFloat(&save, c.style.amount);
    c.style.speed = nextFloat(&save, c.style.speed);
    if (gait) motion_task::send(c);
    const auto s = brain::checked(c.style);
    return void(Serial.printf("%s %s %.2f %.2f\n", motion::kGaits[s.gait].id, motion::kMoods[s.mood].id, s.amount, s.speed));
  }
  if (!strcmp(word, "gesture")) {
    Command c;
    c.type = CommandType::PlayGesture;
    c.gesture = brain::gestureIndex(strtok_r(nullptr, " ", &save));
    if (c.gesture >= 0) return void(motion_task::send(c));
    for (int i = 0; i < brain::kGestureCount; ++i) Serial.printf("%s ", brain::kGestures[i].id);
    return void(Serial.println());
  }
  if (!strcmp(word, "page")) return cockpit::requestPage(static_cast<int>(nextFloat(&save, 0)));
  if (!strcmp(word, "shot")) return cockpit::requestScreenshot();
  if (!strcmp(word, "tap") || !strcmp(word, "swipe")) {
    int v[4];
    const bool swipe = word[0] == 's';
    for (int i = 0; i < (swipe ? 4 : 2); ++i) v[i] = static_cast<int>(nextFloat(&save, 0));
    if (!swipe) v[2] = v[0], v[3] = v[1];
    return cockpit::injectTouch(v[0], v[1], v[2], v[3], static_cast<uint32_t>(nextFloat(&save, 120)));
  }
  if (!strcmp(word, "eyeraise")) {
    if (motion_task::snapshot().state != brain::State::Rest) return void(Serial.println("nur in RUHE"));
    const int px = constrain(static_cast<int>(nextFloat(&save, eyes::kDefaultRaisePx)), 0, eyes::kMaxRaisePx);
    i2c_task::setEyeRaise(px);
    storage::saveEyeRaisePx(px);
    return void(Serial.printf("Augen %d Pixel ueber der Mitte, gespeichert\n", px));
  }
  if (!strcmp(word, "eyes")) {
    const char* name = strtok_r(nullptr, " ", &save);
    const int index = eyes::expressionIndex(name);
    if (index >= 0 || (name && !strcmp(name, "auto"))) return i2c_task::chooseExpression(index);
    for (const char* e : eyes::kExpressionNames) Serial.printf("%s ", e);
    return void(Serial.println("auto"));
  }
  if (!strcmp(word, "level")) {
    const auto s = i2c_task::snapshot();
    if (!s.imuFound) return void(Serial.println("Kein Lagesensor"));
    Command c;
    c.type = CommandType::SetLevel;
    c.up = s.up;
    motion_task::send(c);
    storage::saveLevel(s.up);
    Serial.println("Nulllage gespeichert");
    return;
  }
  if (!strcmp(word, "all")) {
    Command c;
    c.type = CommandType::MoveAll;
    c.value = nextFloat(&save, NAN);
    c.liftDeg = nextFloat(&save, NAN);
    motion_task::send(c);  // fehlt ein Wert, lehnt der Controller ab
    return;
  }
  if (!strcmp(word, "j")) {
    Command c;
    c.type = CommandType::MoveJoint;
    c.joint = jointIndex(strtok_r(nullptr, " ", &save));
    const char* value = strtok_r(nullptr, " ", &save);
    if (c.joint < 0 || !value) return void(Serial.println("j <gelenk> <grad>, z. B. j lf.hip 25"));
    c.value = atof(value);
    motion_task::send(c);
    return;
  }
  Serial.print(kHelp);
}

// Meldet Zustandswechsel und Ablehnungen und merkt sich beim Abschalten die Pose.
void watchState() {
  static servo::Mode lastMode = servo::Mode::Off;
  static uint32_t lastRejected = 0;
  const auto m = motion_task::snapshot();
  if (m.rejectedCommands != lastRejected) {
    lastRejected = m.rejectedCommands;
    Serial.printf("Abgelehnt im Zustand %s%s\n", servo::modeName(m.mode),
                  m.calibration.complete() ? "" : " (nicht kalibriert)");
  }
  static auto lastAuto = servo::LiftCalibrator::State::Idle;
  static int lastLeg = -1;
  if (m.autoLift != lastAuto || m.autoLiftLeg != lastLeg) {
    lastAuto = m.autoLift;
    lastLeg = m.autoLiftLeg;
    Serial.printf("Heber automatisch: %s %s\n", lastLeg < 0 ? "" : servo::kJointNames[lastLeg * 2 + 1], m.autoLiftMessage);
  }
  static brain::State lastState = brain::State::Rest;
  if (m.state != lastState) {
    Serial.printf("Zustand %s -> %s%s\n", brain::stateName(lastState), brain::stateName(m.state),
                  m.dryRun ? " (Trockenlauf)" : "");
    lastState = m.state;
  }
  static bool lastDry = false;
  const bool wasDry = lastDry;
  lastDry = m.dryRun;
  if (m.mode == lastMode) return;
  Serial.printf("Servos %s -> %s\n", servo::modeName(lastMode), servo::modeName(m.mode));
  const bool wasActive = lastMode == servo::Mode::Active || lastMode == servo::Mode::Enabling;
  if (wasActive && !wasDry && (m.mode == servo::Mode::Off || m.mode == servo::Mode::Estop)) storage::savePose(m.pose);
  lastMode = m.mode;
}

}  // namespace

namespace console {

void poll() {
  static char line[kMaxLine];
  static size_t length = 0;
  static bool overflow = false;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') {
      if (length < kMaxLine - 1) line[length++] = c;
      else overflow = true;
      continue;
    }
    line[length] = 0;
    if (overflow) Serial.println("Zeile zu lang");
    else handle(line);
    length = 0;
    overflow = false;
  }
  repeatDrive();
  watchState();
}

}  // namespace console
