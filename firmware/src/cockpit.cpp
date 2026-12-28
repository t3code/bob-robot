#include "cockpit.h"

#include <Arduino.h>
#include <lvgl.h>
#include <src/core/lv_obj_event_private.h>  // lv_hit_test_info_t

#include <atomic>

#include "board.h"
#include "display.h"
#include "gestures.h"
#include "i2c_task.h"
#include "motion_task.h"
#include "net_task.h"
#include "storage.h"
#include "widgets.h"
#include "wireframe.h"

namespace {

using motion_task::CommandType;
using namespace ui;

constexpr uint32_t kFramePeriodMs = 33;
constexpr uint32_t kTextPeriodMs = 250;
constexpr uint32_t kDimAfterMs = 5 * 60000, kOffAfterMs = 30 * 60000;
constexpr uint32_t kBackToStatusMs = 60000;
constexpr uint32_t kShiftPeriodMs = 60000;  // gegen Einbrennen
constexpr uint8_t kBrightness[] = {35, 80, 130, 185, 255};
constexpr uint8_t kDimBrightness = 60;  // gedimmt bleibt der Status lesbar
constexpr float kWakeTurnDps = 25;

constexpr int kWidthPx = board::kLcdWidthPx, kHeightPx = board::kLcdHeightPx;
constexpr int kMarginPx = tokens::kDisplaySafeInsetPx, kContentPx = kWidthPx - 2 * kMarginPx;
constexpr int kPagesTopPx = 48, kPagesHeightPx = 334;
constexpr int kWireHeightPx = 150;
constexpr int kBottomYPx = 386, kBottomHeightPx = 58, kMoreWidthPx = 84;
constexpr float kFullSpeedMmS = 61;  // nur für das laufende Bodenraster

enum Page { kStatus, kMore, kPageCount };

storage::DisplaySettings settings;
std::atomic<bool> kids{false};
bool settingsDirty = false;
uint32_t settingsChangedMs = 0;

lv_obj_t *root, *titleLabel, *stateLabel, *pages[kPageCount];
Button stopButton, moreButton;
int page = kStatus;

enum class Power : uint8_t { On, Dim, Off };
Power power = Power::On;
uint32_t lastActivityMs = 0;

std::atomic<int> wantedPage{-1};
std::atomic<bool> screenshotWanted{false};
std::atomic<uint32_t> frameWorstUs{0}, modelUs{0}, shortTaps{0};

struct Injected {
  int x0, y0, x1, y1;
  uint32_t startMs, durationMs;
};
Injected injected{};
portMUX_TYPE injectLock = portMUX_INITIALIZER_UNLOCKED;

void send(CommandType type, int gesture = -1, float value = 0) {
  motion_task::Command c;
  c.type = type;
  c.gesture = gesture;
  c.value = value;
  motion_task::send(c);
}

// ---------- Helligkeit, Schlaf ----------
void applyBrightness() {
  displaySetBrightness(power == Power::Off ? 0 : power == Power::Dim ? kDimBrightness : kBrightness[settings.brightness]);
}

void setPower(Power next) {
  if (power == next) return;
  power = next;
  applyBrightness();
}

lv_obj_t *shutterTop, *shutterBottom, *shutterLine;

// Bild läuft auf eine Linie zusammen (closed 0..1), die Linie danach auf einen Punkt (1..2).
void setShutter(float closed) {
  const int half = lroundf(constrain(closed, 0.0f, 1.0f) * kHeightPx / 2);
  lv_obj_set_height(shutterTop, half);
  lv_obj_set_height(shutterBottom, half);
  lv_obj_set_y(shutterBottom, kHeightPx - half);
  const float line = closed <= 0 || closed >= 2 ? 0 : closed <= 1 ? 1 : 2 - closed;
  const int width = lroundf(line * (kWidthPx - 20));
  lv_obj_set_size(shutterLine, width, 2);
  lv_obj_set_pos(shutterLine, (kWidthPx - width) / 2, kHeightPx / 2 - 1);
}

float shutter = 0;
float shutterGoal = 0;

void wake() {
  lastActivityMs = millis();
  shutterGoal = 0;
  if (power == Power::Off) setShutter(shutter = 1);
  setPower(Power::On);
}

bool readTouch(int16_t& xPx, int16_t& yPx) {
  const auto s = i2c_task::snapshot();
  static uint32_t seenDowns = 0;
  bool touching = s.touching || s.touchDowns != seenDowns;  // auch melden, was schon wieder losgelassen ist
  if (s.touchDowns != seenDowns && !s.touching) ++shortTaps;
  seenDowns = s.touchDowns;
  xPx = s.touchXPx;
  yPx = s.touchYPx;
  if (settings.flipped) {
    xPx = kWidthPx - 1 - xPx;
    yPx = kHeightPx - 1 - yPx;
  }
  portENTER_CRITICAL(&injectLock);
  const Injected in = injected;
  portEXIT_CRITICAL(&injectLock);
  const uint32_t ageMs = millis() - in.startMs;
  if (in.durationMs && ageMs < in.durationMs) {
    const float u = min(1.0f, ageMs * 1.3f / in.durationMs);  // am Ziel kurz liegen bleiben
    touching = true;
    xPx = in.x0 + lroundf((in.x1 - in.x0) * u);
    yPx = in.y0 + lroundf((in.y1 - in.y0) * u);
  }
  // Die Berührung, die das dunkle Display weckt, drückt noch keine Taste.
  static bool swallow = false;
  if (!touching) swallow = false;
  else if (power == Power::Off || shutterGoal > 0) swallow = true;
  if (touching) wake();
  return touching && !swallow;
}

// ---------- Kopf, NOT-HALT, Seitenwechsel ----------
const char* stateText(const motion_task::Snapshot& m) {
  if (m.mode == servo::Mode::Estop) return "NOT-HALT";
  if (m.mode == servo::Mode::Calibration) return "KALIBRIERUNG";
  if (m.state == brain::State::Sleeping) return "LEGT SICH";
  if (m.dryRun && m.state == brain::State::Active) return "TROCKEN";
  return brain::stateName(m.state);
}

// Auslösen beim ersten Kontakt, Freigeben nur durch langes Drücken.
void onStop(lv_event_t* event) {
  static bool pressedInEstop = false;
  const bool inEstop = motion_task::snapshot().mode == servo::Mode::Estop;
  if (lv_event_get_code(event) == LV_EVENT_PRESSED) {
    pressedInEstop = inEstop;
    if (!inEstop) motion_task::estop();
  } else if (inEstop && pressedInEstop) {
    send(CommandType::ClearEstop);
  }
}

void showPage(int next) {
  page = next;
  for (int i = 0; i < kPageCount; ++i) lv_obj_set_hidden(pages[i], i != page);
  setText(titleLabel, page == kStatus ? "BOB-01" : "MEHR");
  setText(moreButton.label, page == kStatus ? "MEHR" : "ZURÜCK");
}

// Die unteren Tasten gelten bis zum Displayrand, zu den Nachbarn hin aber nur bis zur Mitte der Lücke.
void onEdgeHit(lv_event_t* event) {
  auto* hit = static_cast<lv_hit_test_info_t*>(lv_event_get_param(event));
  lv_area_t a;
  lv_obj_get_coords(lv_event_get_target_obj(event), &a);
  const bool toEdge = lv_event_get_user_data(event) != nullptr;  // rechte Taste
  hit->res = hit->point->y >= a.y1 - 4 && (toEdge ? hit->point->x >= a.x1 - 4 : hit->point->x <= a.x2 + 3);
}

void extendToEdge(const Button& b, bool right) {
  lv_obj_set_ext_click_area(b.frame, kMarginPx + 4);
  lv_obj_add_flag(b.frame, LV_OBJ_FLAG_ADV_HITTEST);
  lv_obj_add_event_cb(b.frame, onEdgeHit, LV_EVENT_HIT_TEST, right ? b.frame : nullptr);
}

void onMore(lv_event_t*) { showPage(page == kStatus ? kMore : kStatus); }

// ---------- Status ----------
lv_draw_buf_t* wireBuffer;
lv_obj_t *wireImage, *message, *factValues[4];
constexpr const char* kFactTitles[] = {"HANDY", "WLAN", "GANG", "CHARAKTER"};

// AN / AUS: Taste kurz halten, damit sie nicht nebenbei auslöst.
struct PowerHold {
  static constexpr uint32_t kHoldMs = 600, kHintMs = 2000;
  Button button;
  lv_obj_t* fill;
  bool pressed = false;
  uint32_t sinceMs = 0, hintUntilMs = 0;
} powerHold;

void onPower(lv_event_t* event) {
  const auto code = lv_event_get_code(event);
  auto& p = powerHold;
  if (code == LV_EVENT_PRESSED) {
    p.pressed = true;
    p.sinceMs = millis();
  } else if ((code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) && p.pressed) {
    p.pressed = false;
    p.hintUntilMs = millis() + PowerHold::kHintMs;
  }
}

void updatePowerHold(const motion_task::Snapshot& m) {
  auto& p = powerHold;
  const bool on = m.state != brain::State::Rest;
  const bool enabled = m.mode != servo::Mode::Estop && m.mode != servo::Mode::Calibration && m.state != brain::State::Fallen && m.state != brain::State::Sleeping;
  setEnabled(p.button, enabled);
  if (!enabled) p.pressed = false;
  const uint32_t heldMs = p.pressed ? millis() - p.sinceMs : 0;
  if (heldMs >= PowerHold::kHoldMs) {
    p.pressed = false;
    p.hintUntilMs = 0;
    send(on ? CommandType::PowerOff : m.calibration.complete() ? CommandType::PowerOn : CommandType::DryRun);
  }
  const int width = p.pressed ? min<int>(kContentPx - 2, (kContentPx - 2) * heldMs / PowerHold::kHoldMs) : 0;
  if (lv_obj_get_width(p.fill) != width) lv_obj_set_width(p.fill, width);
  setText(p.button.label, on ? "AUSSCHALTEN" : m.calibration.complete() ? "EINSCHALTEN" : "TROCKENLAUF");
}

uint16_t rgb565(uint32_t rgb) { return lv_color_to_u16(lv_color_hex(rgb)); }

void createStatus(lv_obj_t* page) {
  wireBuffer = lv_draw_buf_create(kContentPx, kWireHeightPx, LV_COLOR_FORMAT_RGB565, 0);
  if (wireBuffer) {
    lv_draw_buf_clear(wireBuffer, nullptr);
    wireImage = lv_image_create(page);
    lv_image_set_src(wireImage, wireBuffer);
    lv_obj_set_pos(wireImage, kMarginPx, 0);
  }
  message = text(page, kMarginPx, 156, kContentPx, &bob_mono_16, tokens::kColorTextMutedRgb, "", LV_TEXT_ALIGN_CENTER);
  for (int i = 0; i < 4; ++i) {
    text(page, kMarginPx, 184 + i * 21, 100, &bob_mono_16, tokens::kColorTextMutedRgb, kFactTitles[i]);
    factValues[i] = text(page, kMarginPx + 100, 184 + i * 21, kContentPx - 100, &bob_mono_16, tokens::kColorHudRgb, "", LV_TEXT_ALIGN_RIGHT);
  }
  auto& p = powerHold;
  p.button = button(page, kMarginPx, 274, kContentPx, tokens::kTouchMinDisplayPx, "", nullptr);
  lv_obj_add_event_cb(p.button.frame, onPower, LV_EVENT_ALL, nullptr);
  p.fill = box(p.button.frame, 0, 0, 0, tokens::kTouchMinDisplayPx - 2, tokens::kColorTextMutedRgb);
  lv_obj_move_to_index(p.fill, 0);  // hinter die Beschriftung
}

struct Message {
  const char* text;
  uint32_t rgb;
};

// Eine Zeile Klartext: erst was zu tun ist, dann was fehlt, dann was BOB gerade macht.
Message statusMessage(const motion_task::Snapshot& m, const i2c_task::Snapshot& s) {
  constexpr uint32_t kDo = tokens::kColorActiveRgb, kInfo = tokens::kColorTextMutedRgb;
  if (m.mode == servo::Mode::Estop) return {"FREIGEBEN: LANG HALTEN", kDo};
  if (m.state == brain::State::Fallen) return {"BITTE AUFSTELLEN", kDo};
  if (m.mode == servo::Mode::Calibration) return {"AM HANDY BEENDEN", kDo};
  if (powerHold.pressed || millis() < powerHold.hintUntilMs) return {"KURZ HALTEN", kDo};
  if (!s.imuFound) return {"LAGESENSOR FEHLT", kDo};
  if (!s.oledFound) return {"AUGEN FEHLEN", kDo};
  if (m.gesture >= 0) return {brain::kGestures[m.gesture].title, kInfo};
  if (m.dryRun) return {"SERVOS SIND STROMLOS", kInfo};
  if (!m.calibration.complete()) return {"NOCH NICHT KALIBRIERT", kDo};
  if (m.drive.forward != 0 || m.drive.turnLeft != 0) return {"UNTERWEGS", kInfo};
  return {"ALLES OK", kInfo};
}

void updateStatus(const motion_task::Snapshot& m, const i2c_task::Snapshot& s, uint32_t stepMs, bool textDue) {
  updatePowerHold(m);
  const auto attitude = sense::bodyAttitude(s.up, m.level);
  const bool imu = s.imuFound;
  static float travelMm = 0;
  if (m.state == brain::State::Active) travelMm = fmodf(travelMm + m.drive.forward * kFullSpeedMmS * stepMs / 1000, 4000);
  struct Shown {
    motion::Pose pose;
    float roll, pitch, travel;
  };
  static Shown shown{};
  static bool first = true;
  const float roll = imu ? attitude.rollDeg : 0, pitch = imu ? attitude.pitchDeg : 0;
  bool changed = first || fabsf(roll - shown.roll) > 0.15f || fabsf(pitch - shown.pitch) > 0.15f || travelMm != shown.travel;
  for (int j = 0; j < servo::kJointCount; ++j) changed |= fabsf(servo::jointAngle(shown.pose, j) - servo::jointAngle(m.pose, j)) > 0.05f;
  if (wireBuffer && changed) {
    first = false;
    shown = {m.pose, roll, pitch, travelMm};
    static const WireframeStyle style = {rgb565(tokens::kColorBackgroundRgb), rgb565(tokens::kColorTextMutedRgb),
                                         rgb565(tokens::kColorHudRgb), rgb565(tokens::kColorActiveRgb), rgb565(tokens::kColorLineRgb)};
    const uint32_t startUs = micros();
    Wireframe(reinterpret_cast<uint16_t*>(wireBuffer->data), kContentPx, kWireHeightPx).draw(m.pose, travelMm, style, roll, pitch);
    modelUs = micros() - startUs;
    lv_obj_invalidate(wireImage);
  }
  const Message now = statusMessage(m, s);
  setText(message, now.text);
  setTextColor(message, now.rgb);
  if (!textDue) return;
  const auto net = net_task::info();
  char t[24];
  if (net.clients > 1) snprintf(t, sizeof(t), "%d VERBUNDEN", net.clients);
  setText(factValues[0], net.clients > 1 ? t : net.clients ? "VERBUNDEN" : "KEINS");
  setTextColor(factValues[0], net.clients ? tokens::kColorHudRgb : tokens::kColorTextMutedRgb);
  setText(factValues[1], net.running ? net.ssid : "STARTET");
  setText(factValues[2], settings.kids ? "KIDS" : motion::kGaits[m.style.gait].title);
  setText(factValues[3], motion::kMoodTitles[m.style.mood]);
}

// ---------- Mehr ----------
Button dimmer, brighter, flipButton, kidsButton;
lv_obj_t *brightnessBars[5], *moreFacts;

void settingsChanged() {
  settingsDirty = true;
  settingsChangedMs = millis();
}

void onBrightness(lv_event_t* event) {
  const int by = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
  settings.brightness = constrain(settings.brightness + by, 0, 4);
  applyBrightness();
  settingsChanged();
}

void onFlip(lv_event_t*) {
  settings.flipped = !settings.flipped;
  displaySetFlipped(settings.flipped);
  lv_obj_invalidate(lv_screen_active());
  settingsChanged();
}

// Einschalten: antippen. Ausschalten: lange halten, damit Kinder es nicht nebenbei tun.
void onKids(lv_event_t* event) {
  const auto code = lv_event_get_code(event);
  if ((code == LV_EVENT_SHORT_CLICKED && !settings.kids) || (code == LV_EVENT_LONG_PRESSED && settings.kids)) {
    settings.kids = !settings.kids;
    kids = settings.kids;
    send(CommandType::SetKids, -1, settings.kids);
    settingsChanged();
  }
}

void createMore(lv_obj_t* page) {
  constexpr int kH = tokens::kTouchMinDisplayPx;
  text(page, kMarginPx, 0, kContentPx, &bob_mono_16, tokens::kColorTextMutedRgb, "HELLIGKEIT", LV_TEXT_ALIGN_CENTER);
  dimmer = button(page, kMarginPx, 22, 68, kH, "-", onBrightness, reinterpret_cast<void*>(-1));
  brighter = button(page, kWidthPx - kMarginPx - 68, 22, 68, kH, "+", onBrightness, reinterpret_cast<void*>(1));
  for (int i = 0; i < 5; ++i) brightnessBars[i] = box(page, kMarginPx + 80 + i * 19, 22 + kH / 2 - 14, 12, 28, tokens::kColorLineRgb);
  flipButton = button(page, kMarginPx, 90, kContentPx, kH, "BILD DREHEN", onFlip);
  kidsButton = button(page, kMarginPx, 154, kContentPx, kH, "", nullptr);
  lv_obj_add_event_cb(kidsButton.frame, onKids, LV_EVENT_ALL, nullptr);
  moreFacts = text(page, kMarginPx, 222, kContentPx, &bob_mono_16, tokens::kColorTextMutedRgb, "", LV_TEXT_ALIGN_CENTER);
}

void updateMore(const motion_task::Snapshot& m, bool textDue) {
  setEnabled(dimmer, !settings.kids && settings.brightness > 0);
  setEnabled(brighter, !settings.kids && settings.brightness < 4);
  setEnabled(flipButton, !settings.kids);
  setActive(kidsButton, settings.kids);
  setText(kidsButton.label, settings.kids ? "KIDS AN - LANG HALTEN" : "KIDS-SPERRE");
  for (int i = 0; i < 5; ++i) setFill(brightnessBars[i], i <= settings.brightness ? tokens::kColorHudRgb : tokens::kColorLineRgb);
  if (!textDue) return;
  int confirmed = 0;
  for (const auto& j : m.calibration.joints) confirmed += j.confirmed;
  const auto net = net_task::info();
  char t[160];
  snprintf(t, sizeof(t), "WLAN %s\nPASSWORT %s\nKALIBRIERT %d VON %d\nBOB %s  V%d.%d", net.running ? net.ssid : "STARTET", net.password, confirmed,
           servo::kJointCount, FIRMWARE_VERSION, BOARD_REV / 10, BOARD_REV % 10);
  setText(moreFacts, t);
}

// ---------- Systemcheck ----------
lv_obj_t* checkPanel;
lv_obj_t* checkLines[6];
uint32_t checkStartMs = 0, checkLineMs = 0;

void startCheck(uint32_t perLineMs) {
  checkStartMs = millis();
  checkLineMs = perLineMs;
  for (auto* l : checkLines) setText(l, "");
  lv_obj_set_hidden(checkPanel, false);
}

void updateCheck(const motion_task::Snapshot& m, const i2c_task::Snapshot& s) {
  if (!checkLineMs) return;
  const int step = (millis() - checkStartMs) / checkLineMs;
  const bool net = net_task::info().running;
  const struct {
    const char* name;
    bool ok;
    const char* missing;
  } kItems[] = {{"DISPLAY", true, ""},         {"TOUCH", s.touchFound, "FEHLT"}, {"LAGESENSOR", s.imuFound, "FEHLT"},
                {"AUGEN", s.oledFound, "FEHLT"}, {"WLAN", net, "STARTET"},         {"KALIBRIERUNG", m.calibration.complete(), "OFFEN"}};
  for (int i = 0; i < 6 && i < step; ++i) {
    char t[40];
    snprintf(t, sizeof(t), "%-14s%8s", kItems[i].name, kItems[i].ok ? "OK" : kItems[i].missing);
    setText(checkLines[i], t);
    setTextColor(checkLines[i], kItems[i].ok ? tokens::kColorHudRgb : tokens::kColorActiveRgb);
  }
  if (step >= 9) {
    checkLineMs = 0;
    lv_obj_set_hidden(checkPanel, true);
  }
}

// ---------- Aufbau und Takt ----------
void create(bool brownout) {
  lv_obj_t* screen = lv_screen_active();
  lv_obj_set_style_bg_color(screen, lv_color_hex(tokens::kColorBackgroundRgb), 0);
  lv_obj_set_scrollable(screen, false);
  root = box(screen, 0, 0, kWidthPx, kHeightPx, tokens::kColorBackgroundRgb);
  titleLabel = text(root, 24, 14, 130, &bob_mono_20, tokens::kColorHudRgb, "");
  stateLabel = text(root, 128, 17, 128, &bob_mono_16, tokens::kColorTextMutedRgb, "", LV_TEXT_ALIGN_RIGHT);
  box(root, kMarginPx, 41, kContentPx, 1, tokens::kColorLineRgb);

  for (auto*& p : pages) p = box(root, 0, kPagesTopPx, kWidthPx, kPagesHeightPx, tokens::kColorBackgroundRgb);
  createStatus(pages[kStatus]);
  createMore(pages[kMore]);

  checkPanel = box(root, 0, kPagesTopPx, kWidthPx, kPagesHeightPx, tokens::kColorBackgroundRgb);
  lv_obj_set_clickable(checkPanel, true);
  text(checkPanel, 24, 24, 232, &bob_mono_28, tokens::kColorHudRgb, "SYSTEMCHECK");
  for (int i = 0; i < 6; ++i) checkLines[i] = text(checkPanel, 24, 78 + i * 28, 232, &bob_mono_16, tokens::kColorHudRgb, "");
  text(checkPanel, 24, 264, 232, &bob_mono_16, tokens::kColorActiveRgb, brownout ? "AKKU ODER REGLER SCHWACH" : "");

  stopButton = button(root, kMarginPx, kBottomYPx, kContentPx - kMoreWidthPx - 8, kBottomHeightPx, "", nullptr);
  lv_obj_add_event_cb(stopButton.frame, onStop, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(stopButton.frame, onStop, LV_EVENT_LONG_PRESSED, nullptr);
  lv_obj_set_style_bg_color(stopButton.frame, lv_color_hex(tokens::kColorAlarmRgb), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(stopButton.frame, lv_color_hex(tokens::kColorAlarmFillRgb), 0);
  setTextColor(stopButton.label, 0xFFFFFF);

  moreButton = button(root, kWidthPx - kMarginPx - kMoreWidthPx, kBottomYPx, kMoreWidthPx, kBottomHeightPx, "", onMore);
  extendToEdge(stopButton, false);
  extendToEdge(moreButton, true);
  showPage(kStatus);

  lv_obj_t* top = lv_layer_top();
  shutterTop = box(top, 0, 0, kWidthPx, 0, 0);
  shutterBottom = box(top, 0, kHeightPx, kWidthPx, 0, 0);
  shutterLine = box(top, 0, 0, 0, 2, tokens::kColorHudRgb);
}

void updatePower(const motion_task::Snapshot& m, const i2c_task::Snapshot& s) {
  static brain::State lastState = brain::State::Rest;
  static servo::Mode lastMode = servo::Mode::Off;
  if (m.state != lastState || m.mode != lastMode) {
    const bool wasOff = power == Power::Off;
    if (m.state != brain::State::Rest || lastState != brain::State::Sleeping) wake();
    if (m.state == brain::State::Waking && wasOff) startCheck(130);
    lastState = m.state;
    lastMode = m.mode;
  }
  // Beim Hinlegen fällt das Bild zusammen, bevor die Servos stromlos werden.
  if (m.state == brain::State::Sleeping && m.stateTimeS > motion::kPowerOffDurationS - 0.7f) shutterGoal = 2;
  const bool moving = s.imuFound && fabsf(s.gyroDps.x) + fabsf(s.gyroDps.y) + fabsf(s.gyroDps.z) > kWakeTurnDps;
  const bool busy = m.state != brain::State::Rest || m.mode != servo::Mode::Off;
  if (power != Power::Off && shutterGoal == 0) {
    // Am USB (PC) bleibt das Bild hell. Ein reines Ladegerät erkennt der Chip nicht.
    if (HWCDC::isPlugged() || moving || (m.drive.forward != 0 || m.drive.turnLeft != 0 || m.gesture >= 0)) wake();
    const uint32_t idleMs = millis() - lastActivityMs;  // Zeit erst nach wake() lesen, sonst läuft die Differenz über und das Bild geht aus
    if (idleMs > kOffAfterMs && !busy) shutterGoal = 2;
    else if (idleMs > kDimAfterMs) setPower(Power::Dim);
  }
  if (shutter != shutterGoal) {
    const float step = kFramePeriodMs / 260.0f;
    shutter += constrain(shutterGoal - shutter, -step, step);
    setShutter(shutter);
    if (shutter >= 2) setPower(Power::Off);
  }
}

void update(uint32_t stepMs) {
  const auto m = motion_task::snapshot();
  const auto s = i2c_task::snapshot();
  updatePower(m, s);
  const uint32_t nowMs = millis();
  if (settingsDirty && nowMs - settingsChangedMs > 1500 && m.state == brain::State::Rest) {  // Flash schreiben stört den Takt, also nur in Ruhe
    settingsDirty = false;
    storage::saveDisplaySettings(settings);
  }
  if (power == Power::Off) return;

  static uint32_t lastTextMs = 0, lastShiftMs = 0;
  const bool textDue = nowMs - lastTextMs >= kTextPeriodMs;
  if (textDue) lastTextMs = nowMs;
  const int wanted = wantedPage.exchange(-1);
  if (wanted >= 0 && wanted < kPageCount) showPage(wanted);
  if (wanted == kPageCount) startCheck(280);
  if (page != kStatus && nowMs - lastActivityMs > kBackToStatusMs) showPage(kStatus);
  if (nowMs - lastShiftMs > kShiftPeriodMs) {
    static int corner = 0;
    lastShiftMs = nowMs;
    corner = (corner + 1) % 4;
    lv_obj_set_pos(root, corner == 1 || corner == 2 ? 2 : 0, corner >= 2 ? 2 : 0);
  }

  const bool estop = m.mode == servo::Mode::Estop;
  setText(stateLabel, stateText(m));
  setTextColor(stateLabel, estop || m.state == brain::State::Fallen ? tokens::kColorAlarmRgb : m.state == brain::State::Active ? tokens::kColorHudRgb : tokens::kColorTextMutedRgb);
  setText(stopButton.label, estop ? "FREIGEBEN" : "NOT-HALT");
  setFill(stopButton.frame, estop ? tokens::kColorLineRgb : tokens::kColorAlarmFillRgb);

  updateCheck(m, s);
  if (page == kStatus) updateStatus(m, s, stepMs, textDue);
  else updateMore(m, textDue);
}

void run(void* argument) {
  if (!displayLvglBegin(1, readTouch)) {  // LVGL zeichnet sofort, den Takt gibt diese Schleife vor
    Serial.println("LVGL: zu wenig Speicher");
    vTaskDelete(nullptr);
  }
  settings = storage::loadDisplaySettings();
  kids = settings.kids;
  if (settings.kids) send(CommandType::SetKids, -1, 1);
  displaySetFlipped(settings.flipped);
  create(argument != nullptr);
  lastActivityMs = millis();
  startCheck(argument ? 700 : 280);
  applyBrightness();
  TickType_t next = xTaskGetTickCount();
  uint32_t lastMs = millis();
  for (;;) {
    if (xTaskDelayUntil(&next, pdMS_TO_TICKS(kFramePeriodMs)) == pdFALSE) {
      next = xTaskGetTickCount();
      vTaskDelay(1);
    }
    const uint32_t startUs = micros(), nowMs = millis();
    update(nowMs - lastMs);
    lastMs = nowMs;
    lv_timer_handler();
    const uint32_t tookUs = micros() - startUs;
    if (tookUs > frameWorstUs) frameWorstUs = tookUs;
    if (screenshotWanted.exchange(false)) displayScreenshot(Serial);
  }
}

}  // namespace

namespace cockpit {

void begin(bool brownout) { xTaskCreatePinnedToCore(run, "ui", 12288, brownout ? &kids : nullptr, 1, nullptr, 1); }
bool kidsLock() { return kids; }

Stats stats() {
  static uint32_t lastMs = 0, lastFrames = 0;
  const uint32_t nowMs = millis(), frames = displayFrameCount();
  const Stats s{(frames - lastFrames) * 1000.0f / max<uint32_t>(1, nowMs - lastMs), frameWorstUs.exchange(0), modelUs,
                power == Power::On ? "hell" : power == Power::Dim ? "gedimmt" : "aus", shortTaps};
  lastMs = nowMs;
  lastFrames = frames;
  return s;
}

void requestPage(int page) { wantedPage = page; }
void requestScreenshot() { screenshotWanted = true; }

void injectTouch(int x0Px, int y0Px, int x1Px, int y1Px, uint32_t durationMs) {
  portENTER_CRITICAL(&injectLock);
  injected = {x0Px, y0Px, x1Px, y1Px, millis(), durationMs};
  portEXIT_CRITICAL(&injectLock);
}

}  // namespace cockpit
