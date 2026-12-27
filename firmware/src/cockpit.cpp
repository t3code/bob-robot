#include "cockpit.h"

#include <Arduino.h>
#include <lvgl.h>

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
constexpr uint32_t kDimAfterMs = 30000, kOffAfterMs = 300000;
constexpr uint32_t kShiftPeriodMs = 60000;  // gegen Einbrennen
constexpr uint8_t kBrightness[] = {35, 80, 130, 185, 255};
constexpr uint8_t kDimBrightness = 18;
constexpr float kWakeTurnDps = 25;

constexpr int kWidthPx = board::kLcdWidthPx, kHeightPx = board::kLcdHeightPx;
constexpr int kMarginPx = tokens::kDisplaySafeInsetPx, kContentPx = kWidthPx - 2 * kMarginPx;
constexpr int kPagesTopPx = 48, kPagesHeightPx = 318, kPageCount = 5;
constexpr int kWireHeightPx = 180;
constexpr int kStopWidthPx = kContentPx, kStopHeightPx = 58;
constexpr float kFullSpeedMmS = 55;  // nur für das laufende Bodenraster

constexpr const char* kPageTitles[kPageCount] = {"BOB-01", "TELEMETRIE", "AKTION", "VERBINDEN", "SYSTEM"};
constexpr const char* kActionIds[] = {"wave", "hula", "dance", "joy", "paw", "bow"};
constexpr int kActionCount = 6;
constexpr const char* kJointTitles[servo::kJointCount] = {"VL HÜFTE", "VL HEBEN", "VR HÜFTE", "VR HEBEN",
                                                          "HL HÜFTE", "HL HEBEN", "HR HÜFTE", "HR HEBEN"};

storage::DisplaySettings settings;
std::atomic<bool> kids{false};
bool settingsDirty = false;
uint32_t settingsChangedMs = 0;

lv_obj_t *root, *titleLabel, *stateLabel, *pages, *tiles[kPageCount], *dots[kPageCount];
Button stopButton;

enum class Power : uint8_t { On, Dim, Off };
Power power = Power::On;
uint32_t lastActivityMs = 0;

std::atomic<int> wantedPage{-1};
std::atomic<bool> screenshotWanted{false};
std::atomic<uint32_t> frameWorstUs{0}, modelUs{0};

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
  bool touching = s.touching;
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

// ---------- Kopf, Punkte, NOT-HALT ----------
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

int activePage() {
  for (int i = 0; i < kPageCount; ++i)
    if (lv_tileview_get_tile_active(pages) == tiles[i]) return i;
  return 0;
}

// ---------- HOME ----------
lv_draw_buf_t* wireBuffer;
lv_obj_t *wireImage, *attitudeLabels[2], *homeHint;

// Schieber AN / AUS: bis zum Anschlag ziehen und kurz halten.
struct PowerSlider {
  static constexpr int kHeight = 64, kKnob = 84, kTravel = kContentPx - kKnob - 8;
  static constexpr uint32_t kHoldMs = 450, kWaitMs = 900;
  lv_obj_t *track, *knob, *knobLabel, *hint, *fill;
  bool dragging = false, fired = false, on = false;
  int grabX = 0, x = 0;
  uint32_t atEndSinceMs = 0, firedMs = 0;
} slider;

int pointerX() {
  lv_point_t p;
  lv_indev_get_point(lv_indev_active(), &p);
  return p.x;
}

void onSlider(lv_event_t* event) {
  const auto code = lv_event_get_code(event);
  if (lv_obj_has_state(slider.track, LV_STATE_DISABLED)) return;
  if (code == LV_EVENT_PRESSED) {
    lv_area_t a;
    lv_obj_get_coords(slider.knob, &a);
    const int px = pointerX();
    slider.dragging = !slider.fired && px >= a.x1 - 12 && px <= a.x2 + 12;  // nur am Griff
    slider.grabX = px - slider.x;
    slider.atEndSinceMs = 0;
  } else if (code == LV_EVENT_PRESSING && slider.dragging) {
    slider.x = constrain(pointerX() - slider.grabX, 0, PowerSlider::kTravel);
  } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
    slider.dragging = false;
  }
}

void updateSlider(const motion_task::Snapshot& m) {
  auto& s = slider;
  const uint32_t nowMs = millis();
  s.on = m.state != brain::State::Rest && m.state != brain::State::Sleeping;
  const bool enabled = m.mode != servo::Mode::Estop && m.mode != servo::Mode::Calibration && m.state != brain::State::Fallen && m.state != brain::State::Sleeping;
  lv_obj_set_state(s.track, LV_STATE_DISABLED, !enabled);
  const int home = s.on ? PowerSlider::kTravel : 0, end = PowerSlider::kTravel - home;
  if (!enabled) s.dragging = false;
  if (s.fired && nowMs - s.firedMs > PowerSlider::kWaitMs) s.fired = false;
  if (s.dragging && abs(s.x - end) < 6) {
    if (!s.atEndSinceMs) s.atEndSinceMs = nowMs;
    if (nowMs - s.atEndSinceMs >= PowerSlider::kHoldMs) {
      send(s.on ? CommandType::PowerOff : m.calibration.complete() ? CommandType::PowerOn : CommandType::DryRun);
      s.dragging = false;
      s.fired = true;
      s.firedMs = nowMs;
    }
  } else {
    s.atEndSinceMs = 0;
  }
  if (!s.dragging && !s.fired) s.x += (home - s.x) / 2 + (home > s.x) - (home < s.x);
  if (abs(home - s.x) <= 1 && !s.dragging && !s.fired) s.x = home;
  if (lv_obj_get_x(s.knob) != s.x + 3) lv_obj_set_x(s.knob, s.x + 3);
  const int held = s.atEndSinceMs ? min<int>(kContentPx - 2, (kContentPx - 2) * (nowMs - s.atEndSinceMs) / PowerSlider::kHoldMs) : 0;
  if (lv_obj_get_width(s.fill) != held) lv_obj_set_width(s.fill, held);
  setFill(s.knob, !enabled ? tokens::kColorLineRgb : s.dragging || s.fired ? tokens::kColorActiveRgb : tokens::kColorHudRgb);
  setText(s.knobLabel, s.on ? "AN" : "AUS");
  setText(s.hint, !enabled ? "GESPERRT" : s.on ? "AUS" : m.calibration.complete() ? "AN" : "TROCKENLAUF");
  const int hintX = s.on ? 8 : PowerSlider::kKnob + 8;
  if (lv_obj_get_x(s.hint) != hintX) lv_obj_set_x(s.hint, hintX);
}

uint16_t rgb565(uint32_t rgb) { return lv_color_to_u16(lv_color_hex(rgb)); }

void createHome(lv_obj_t* page) {
  wireBuffer = lv_draw_buf_create(kContentPx, kWireHeightPx, LV_COLOR_FORMAT_RGB565, 0);
  if (wireBuffer) {
    lv_draw_buf_clear(wireBuffer, nullptr);
    wireImage = lv_image_create(page);
    lv_image_set_src(wireImage, wireBuffer);
    lv_obj_set_pos(wireImage, kMarginPx, 0);
  }
  attitudeLabels[0] = text(page, kMarginPx, 186, kContentPx / 2, &bob_mono_16, tokens::kColorHudRgb, "");
  attitudeLabels[1] = text(page, kWidthPx / 2, 186, kContentPx / 2, &bob_mono_16, tokens::kColorHudRgb, "", LV_TEXT_ALIGN_RIGHT);

  auto& s = slider;
  s.track = panel(page, kMarginPx, 216, kContentPx, PowerSlider::kHeight, tokens::kColorTextMutedRgb);
  lv_obj_set_clickable(s.track, true);
  lv_obj_set_scroll_chain(s.track, false);  // Schieben blättert nicht die Seite um
  lv_obj_set_press_lock(s.track, true);
  lv_obj_add_event_cb(s.track, onSlider, LV_EVENT_ALL, nullptr);
  s.fill = box(s.track, 0, 0, 0, PowerSlider::kHeight - 2, tokens::kColorLineRgb);
  s.hint = text(s.track, 0, 21, kContentPx - PowerSlider::kKnob - 16, &bob_mono_20, tokens::kColorTextMutedRgb, "", LV_TEXT_ALIGN_CENTER);
  s.knob = box(s.track, 3, 3, PowerSlider::kKnob, PowerSlider::kHeight - 8, tokens::kColorHudRgb);
  s.knobLabel = text(s.knob, 0, 17, PowerSlider::kKnob, &bob_mono_20, tokens::kColorBackgroundRgb, "", LV_TEXT_ALIGN_CENTER);
  homeHint = text(page, kMarginPx, 290, kContentPx, &bob_mono_16, tokens::kColorTextMutedRgb, "", LV_TEXT_ALIGN_CENTER);
}

void updateHome(const motion_task::Snapshot& m, const sense::BodyAttitude& attitude, bool imu, uint32_t stepMs, bool textDue) {
  updateSlider(m);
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
  if (!textDue) return;
  char t[32];
  snprintf(t, sizeof(t), imu ? "ROLL %+05.1f" : "ROLL --.-", roll);
  setText(attitudeLabels[0], t);
  snprintf(t, sizeof(t), imu ? "NICK %+05.1f" : "NICK --.-", pitch);
  setText(attitudeLabels[1], t);
  setText(homeHint, m.mode == servo::Mode::Estop          ? "ERST NOT-HALT FREIGEBEN"
                    : m.state == brain::State::Fallen     ? "BITTE AUFSTELLEN"
                    : m.mode == servo::Mode::Calibration  ? "AM HANDY BEENDEN"
                    : m.dryRun                            ? "SERVOS BLEIBEN STROMLOS"
                    : !m.calibration.complete()           ? "NOCH NICHT KALIBRIERT"
                                                          : "ZIEHEN UND KURZ HALTEN");
}

// ---------- TELEMETRIE ----------
lv_obj_t *barMarks[servo::kJointCount], *barValues[servo::kJointCount], *factValues[6];
constexpr const char* kFactTitles[] = {"LAGE", "WLAN", "HANDYS", "STROM", "LAUFZEIT", "SPEICHER"};
constexpr int kBarWidthPx = 100;

void createTelemetry(lv_obj_t* page) {
  for (int i = 0; i < servo::kJointCount; ++i) {
    const int y = i * 21;
    text(page, kMarginPx, y, 84, &bob_mono_16, tokens::kColorTextMutedRgb, kJointTitles[i]);
    lv_obj_t* track = box(page, kMarginPx + 86, y + 6, kBarWidthPx, 8, tokens::kColorSurfaceRgb);
    lv_obj_set_style_border_width(track, 1, 0);
    lv_obj_set_style_border_color(track, lv_color_hex(tokens::kColorLineRgb), 0);
    barMarks[i] = box(page, kMarginPx + 86, y + 3, 4, 14, tokens::kColorHudRgb);
    barValues[i] = text(page, kWidthPx - kMarginPx - 56, y, 56, &bob_mono_16, tokens::kColorHudRgb, "", LV_TEXT_ALIGN_RIGHT);
  }
  box(page, kMarginPx, 176, kContentPx, 1, tokens::kColorLineRgb);
  for (int i = 0; i < 6; ++i) {
    text(page, kMarginPx, 184 + i * 21, 80, &bob_mono_16, tokens::kColorTextMutedRgb, kFactTitles[i]);
    factValues[i] = text(page, kMarginPx + 80, 184 + i * 21, kContentPx - 80, &bob_mono_16, tokens::kColorHudRgb, "", LV_TEXT_ALIGN_RIGHT);
  }
}

void updateTelemetry(const motion_task::Snapshot& m, const sense::BodyAttitude& attitude, bool imu, bool textDue) {
  for (int i = 0; i < servo::kJointCount; ++i) {
    const float lo = i % 2 ? motion::kLiftMinDeg : motion::kHipOutMinDeg, hi = i % 2 ? motion::kLiftMaxDeg : motion::kHipOutMaxDeg;
    const float u = constrain((servo::jointAngle(m.pose, i) - lo) / (hi - lo), 0.0f, 1.0f);
    const int x = kMarginPx + 86 + lroundf(u * (kBarWidthPx - 4));
    if (lv_obj_get_x(barMarks[i]) != x) lv_obj_set_x(barMarks[i], x);
  }
  if (!textDue) return;
  char t[40];
  for (int i = 0; i < servo::kJointCount; ++i) {
    snprintf(t, sizeof(t), "%.0f°", servo::jointAngle(m.pose, i));
    setText(barValues[i], t);
  }
  if (imu) snprintf(t, sizeof(t), "R %+.1f N %+.1f", attitude.rollDeg, attitude.pitchDeg);
  else snprintf(t, sizeof(t), "SENSOR FEHLT");
  setText(factValues[0], t);
  const auto net = net_task::info();
  setText(factValues[1], net.running ? net.ssid : "STARTET");
  snprintf(t, sizeof(t), "%d", net.clients);
  setText(factValues[2], t);
  setText(factValues[3], "EXT");  // der Roboterakku wird nicht gemessen
  const uint32_t s = millis() / 1000;
  snprintf(t, sizeof(t), "%lu:%02lu:%02lu", static_cast<unsigned long>(s / 3600), static_cast<unsigned long>(s / 60 % 60), static_cast<unsigned long>(s % 60));
  setText(factValues[4], t);
  snprintf(t, sizeof(t), "%u kB FREI", static_cast<unsigned>(ESP.getFreeHeap() >> 10));
  setText(factValues[5], t);
}

// ---------- AKTION ----------
Button actionButtons[kActionCount];
int actionIndex[kActionCount];
lv_obj_t* actionHint;

void onAction(lv_event_t* event) { send(CommandType::PlayGesture, static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(event)))); }

void createActions(lv_obj_t* page) {
  constexpr int kGap = 8, kW = (kContentPx - kGap) / 2, kH = 86;
  for (int i = 0; i < kActionCount; ++i) {
    actionIndex[i] = brain::gestureIndex(kActionIds[i]);
    actionButtons[i] = button(page, kMarginPx + (i % 2) * (kW + kGap), (i / 2) * (kH + kGap), kW, kH, brain::kGestures[actionIndex[i]].title,
                              onAction, reinterpret_cast<void*>(static_cast<intptr_t>(actionIndex[i])));
  }
  actionHint = text(page, kMarginPx, 290, kContentPx, &bob_mono_16, tokens::kColorTextMutedRgb, "", LV_TEXT_ALIGN_CENTER);
}

void updateActions(const motion_task::Snapshot& m) {
  const bool ready = m.state == brain::State::Active;
  for (int i = 0; i < kActionCount; ++i) {
    setEnabled(actionButtons[i], ready);
    setActive(actionButtons[i], ready && m.gesture == actionIndex[i]);
  }
  setText(actionHint, ready ? "ANTIPPEN" : "ERST EINSCHALTEN");
}

// ---------- VERBINDEN ----------
lv_obj_t *qrCode, *connectLabel;
Button connectToggle;
bool showSite = false;

void onConnectToggle(lv_event_t*) { showSite = !showSite; }

void createConnect(lv_obj_t* page) {
  constexpr int kQr = 184, kFrame = kQr + 20;
  // Heller Rand gehört zum QR-Code, sonst erkennen ihn viele Handys nicht.
  lv_obj_t* frame = box(page, (kWidthPx - kFrame) / 2, 0, kFrame, kFrame, 0xFFFFFF);
  qrCode = lv_qrcode_create(frame);
  lv_qrcode_set_size(qrCode, kQr);
  lv_qrcode_set_dark_color(qrCode, lv_color_black());
  lv_qrcode_set_light_color(qrCode, lv_color_white());
  lv_obj_center(qrCode);
  connectLabel = text(page, kMarginPx, kFrame + 7, kContentPx, &bob_mono_16, tokens::kColorHudRgb, "WLAN STARTET", LV_TEXT_ALIGN_CENTER);
  connectToggle = button(page, kMarginPx, 258, kContentPx, tokens::kTouchMinDisplayPx, "", onConnectToggle);
}

void updateConnect() {
  static int shown = -1;
  const auto info = net_task::info();
  if (!info.running) return;
  setText(connectToggle.label, showSite ? "ZURÜCK ZU 1: WLAN" : "WEITER ZU 2: SEITE");
  if (shown == showSite) return;
  shown = showSite;
  char code[120], label[96];
  if (showSite) {
    snprintf(code, sizeof(code), "%s", info.address);
    snprintf(label, sizeof(label), "2: SEITE ÖFFNEN\n%s", info.address);
  } else {
    snprintf(code, sizeof(code), "WIFI:T:WPA;S:%s;P:%s;;", info.ssid, info.password);
    snprintf(label, sizeof(label), "1: WLAN %s\n%s", info.ssid, info.password);
  }
  lv_qrcode_update(qrCode, code, strlen(code));
  setText(connectLabel, label);
}

// ---------- SYSTEM ----------
Button dimmer, brighter, flipButton, kidsButton;
lv_obj_t *brightnessBars[5], *systemFacts;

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
    send(CommandType::SetPeriod, -1, settings.kids ? brain::kKidsPeriodS : brain::kDefaultPeriodS);
    settingsChanged();
  }
}

void createSystem(lv_obj_t* page) {
  constexpr int kH = tokens::kTouchMinDisplayPx;
  text(page, kMarginPx, 0, kContentPx, &bob_mono_16, tokens::kColorTextMutedRgb, "HELLIGKEIT", LV_TEXT_ALIGN_CENTER);
  dimmer = button(page, kMarginPx, 22, 68, kH, "-", onBrightness, reinterpret_cast<void*>(-1));
  brighter = button(page, kWidthPx - kMarginPx - 68, 22, 68, kH, "+", onBrightness, reinterpret_cast<void*>(1));
  for (int i = 0; i < 5; ++i) brightnessBars[i] = box(page, kMarginPx + 80 + i * 19, 22 + kH / 2 - 14, 12, 28, tokens::kColorLineRgb);
  flipButton = button(page, kMarginPx, 90, kContentPx, kH, "BILD DREHEN", onFlip);
  kidsButton = button(page, kMarginPx, 154, kContentPx, kH, "", nullptr);
  lv_obj_add_event_cb(kidsButton.frame, onKids, LV_EVENT_ALL, nullptr);
  systemFacts = text(page, kMarginPx, 222, kContentPx, &bob_mono_16, tokens::kColorTextMutedRgb, "", LV_TEXT_ALIGN_CENTER);
}

void updateSystem(const motion_task::Snapshot& m, bool textDue) {
  setEnabled(dimmer, !settings.kids && settings.brightness > 0);
  setEnabled(brighter, !settings.kids && settings.brightness < 4);
  setEnabled(flipButton, !settings.kids);
  setActive(kidsButton, settings.kids);
  setText(kidsButton.label, settings.kids ? "KIDS AN - LANG HALTEN" : "KIDS-SPERRE");
  for (int i = 0; i < 5; ++i) setFill(brightnessBars[i], i <= settings.brightness ? tokens::kColorHudRgb : tokens::kColorLineRgb);
  if (!textDue) return;
  int confirmed = 0;
  for (const auto& j : m.calibration.joints) confirmed += j.confirmed;
  char t[120];
  snprintf(t, sizeof(t), "KALIBRIERT %d VON %d\nAM HANDY EINSTELLEN\n\nBOB %s  V%d.%d", confirmed, servo::kJointCount, FIRMWARE_VERSION, BOARD_REV / 10, BOARD_REV % 10);
  setText(systemFacts, t);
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

  pages = lv_tileview_create(root);
  lv_obj_set_pos(pages, 0, kPagesTopPx);
  lv_obj_set_size(pages, kWidthPx, kPagesHeightPx);
  lv_obj_set_style_bg_opa(pages, LV_OPA_TRANSP, 0);
  lv_obj_set_scrollbar_mode(pages, LV_SCROLLBAR_MODE_OFF);
  for (int i = 0; i < kPageCount; ++i) {
    tiles[i] = lv_tileview_add_tile(pages, i, 0, static_cast<lv_dir_t>((i ? LV_DIR_LEFT : 0) | (i < kPageCount - 1 ? LV_DIR_RIGHT : 0)));
    lv_obj_set_scrollable(tiles[i], false);
    dots[i] = box(root, kWidthPx / 2 - kPageCount * 9 + i * 18 + 3, 371, 12, 4, tokens::kColorLineRgb);
  }
  createHome(tiles[0]);
  createTelemetry(tiles[1]);
  createActions(tiles[2]);
  createConnect(tiles[3]);
  createSystem(tiles[4]);

  checkPanel = box(root, 0, kPagesTopPx, kWidthPx, kPagesHeightPx, tokens::kColorBackgroundRgb);
  lv_obj_set_clickable(checkPanel, true);
  text(checkPanel, 24, 24, 232, &bob_mono_28, tokens::kColorHudRgb, "SYSTEMCHECK");
  for (int i = 0; i < 6; ++i) checkLines[i] = text(checkPanel, 24, 78 + i * 28, 232, &bob_mono_16, tokens::kColorHudRgb, "");
  text(checkPanel, 24, 264, 232, &bob_mono_16, tokens::kColorActiveRgb, brownout ? "AKKU ODER REGLER SCHWACH" : "");

  stopButton = button(root, (kWidthPx - kStopWidthPx) / 2, 386, kStopWidthPx, kStopHeightPx, "", nullptr);
  lv_obj_add_event_cb(stopButton.frame, onStop, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(stopButton.frame, onStop, LV_EVENT_LONG_PRESSED, nullptr);
  lv_obj_set_style_bg_color(stopButton.frame, lv_color_hex(tokens::kColorAlarmRgb), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(stopButton.frame, lv_color_hex(tokens::kColorAlarmFillRgb), 0);
  setTextColor(stopButton.label, 0xFFFFFF);

  lv_obj_t* top = lv_layer_top();
  shutterTop = box(top, 0, 0, kWidthPx, 0, 0);
  shutterBottom = box(top, 0, kHeightPx, kWidthPx, 0, 0);
  shutterLine = box(top, 0, 0, 0, 2, tokens::kColorHudRgb);
}

void updatePower(const motion_task::Snapshot& m, const i2c_task::Snapshot& s) {
  const uint32_t nowMs = millis();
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
    const uint32_t idleMs = nowMs - lastActivityMs;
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
  if (wanted >= 0 && wanted < kPageCount) lv_tileview_set_tile_by_index(pages, wanted, 0, LV_ANIM_OFF);
  if (wanted == kPageCount) startCheck(280);
  const int page = activePage();
  static int shownPage = -1;
  if (page != shownPage) {
    shownPage = page;
    setText(titleLabel, kPageTitles[page]);
    for (int i = 0; i < kPageCount; ++i) setFill(dots[i], i == page ? tokens::kColorHudRgb : tokens::kColorLineRgb);
  }
  if (nowMs - lastShiftMs > kShiftPeriodMs) {
    static int corner = 0;
    lastShiftMs = nowMs;
    corner = (corner + 1) % 4;
    lv_obj_set_pos(root, corner == 1 || corner == 2 ? 2 : 0, corner >= 2 ? 2 : 0);
  }

  const bool estop = m.mode == servo::Mode::Estop;
  setText(stateLabel, stateText(m));
  setTextColor(stateLabel, estop || m.state == brain::State::Fallen ? tokens::kColorAlarmRgb : m.state == brain::State::Active ? tokens::kColorHudRgb : tokens::kColorTextMutedRgb);
  setText(stopButton.label, estop ? "HALTEN = FREIGEBEN" : "NOT-HALT");
  setFill(stopButton.frame, estop ? tokens::kColorLineRgb : tokens::kColorAlarmFillRgb);

  updateCheck(m, s);
  const auto attitude = sense::bodyAttitude(s.up, m.level);
  switch (page) {
    case 0: updateHome(m, attitude, s.imuFound, stepMs, textDue); break;
    case 1: updateTelemetry(m, attitude, s.imuFound, textDue); break;
    case 2: updateActions(m); break;
    case 3: updateConnect(); break;
    case 4: updateSystem(m, textDue); break;
  }
}

void run(void* argument) {
  if (!displayLvglBegin(1, readTouch)) {  // LVGL zeichnet sofort, den Takt gibt diese Schleife vor
    Serial.println("LVGL: zu wenig Speicher");
    vTaskDelete(nullptr);
  }
  settings = storage::loadDisplaySettings();
  kids = settings.kids;
  if (settings.kids) send(CommandType::SetPeriod, -1, brain::kKidsPeriodS);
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
                power == Power::On ? "hell" : power == Power::Dim ? "gedimmt" : "aus"};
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
