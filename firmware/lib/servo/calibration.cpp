#include "calibration.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace servo {
namespace {

// Auf V1 oder V1.1 anderweitig belegt, Strapping-Pin oder intern (Flash, PSRAM, USB)
constexpr int8_t kAllowedPins[] = {1, 2, 5, 6, 7, 8, 15, 16, 42};
constexpr int kFormatVersion = 1;

}  // namespace

float& jointAngle(motion::Pose& pose, int joint) {
  auto& leg = pose[joint / 2];
  return isHip(joint) ? leg.hipOutDeg : leg.liftDeg;
}

float jointAngle(const motion::Pose& pose, int joint) {
  const auto& leg = pose[joint / 2];
  return isHip(joint) ? leg.hipOutDeg : leg.liftDeg;
}

motion::Pose mountPose() {
  motion::Pose p;
  p.fill({kMountHipOutDeg, kMountLiftDeg});
  return p;
}

float Calibration::pulseUs(int joint, float angleDeg) const {
  const auto& c = joints[joint];
  const float us = kCenterPulseUs + c.direction * c.usPerDeg * (angleDeg - mountDeg(joint) + c.trimDeg);
  return us > kMinPulseUs ? std::min(us, kMaxPulseUs) : kMinPulseUs;
}

std::string Calibration::problem() const {
  for (int i = 0; i < kJointCount; ++i) {
    const auto& c = joints[i];
    const std::string name = std::string(kJointNames[i]) + ": ";
    if (std::find(std::begin(kAllowedPins), std::end(kAllowedPins), c.pin) == std::end(kAllowedPins))
      return name + "Pin nicht erlaubt";
    for (int k = 0; k < i; ++k)
      if (joints[k].pin == c.pin) return name + "Pin doppelt belegt";
    if (c.direction != 1 && c.direction != -1) return name + "Richtung muss 1 oder -1 sein";
    if (!(std::fabs(c.trimDeg) <= kMaxTrimDeg)) return name + "Nullpunkt zu weit verschoben, Hebel umstecken";
    if (!(c.usPerDeg >= kMinUsPerDeg && c.usPerDeg <= kMaxUsPerDeg)) return name + "Massstab unplausibel";
    const float lowDeg = isHip(i) ? motion::kHipOutMinDeg : motion::kLiftMinDeg;
    const float highDeg = isHip(i) ? motion::kHipOutMaxDeg : motion::kLiftMaxDeg;
    for (float deg : {lowDeg, highDeg}) {
      const float us = kCenterPulseUs + c.direction * c.usPerDeg * (deg - mountDeg(i) + c.trimDeg);
      if (us < kMinPulseUs || us > kMaxPulseUs) return name + "Servoweg reicht nicht bis zur Grenze";
    }
  }
  return "";
}

bool Calibration::complete() const {
  return std::all_of(joints.begin(), joints.end(), [](const auto& c) { return c.confirmed; }) && problem().empty();
}

std::string Calibration::toJson() const {
  JsonDocument doc;
  doc["version"] = kFormatVersion;
  for (int i = 0; i < kJointCount; ++i) {
    JsonObject o = doc["joints"][kJointNames[i]].to<JsonObject>();
    o["pin"] = joints[i].pin;
    o["direction"] = joints[i].direction;
    o["trimDeg"] = joints[i].trimDeg;
    o["usPerDeg"] = joints[i].usPerDeg;
    o["confirmed"] = joints[i].confirmed;
  }
  std::string out;
  serializeJson(doc, out);
  return out;
}

bool Calibration::fromJson(const char* json, Calibration& out, std::string& error) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) {
    error = "kein gueltiges JSON";
    return false;
  }
  if (doc["version"] != kFormatVersion) {
    error = "unbekannte Version";
    return false;
  }
  Calibration c;
  for (int i = 0; i < kJointCount; ++i) {
    JsonObject o = doc["joints"][kJointNames[i]];
    if (!o["pin"].is<int8_t>() || !o["direction"].is<int8_t>() || !o["trimDeg"].is<float>() || !o["usPerDeg"].is<float>()) {
      error = std::string(kJointNames[i]) + ": Angaben fehlen";
      return false;
    }
    c.joints[i] = {o["pin"], o["direction"], o["trimDeg"], o["usPerDeg"], o["confirmed"] | false};
  }
  error = c.problem();
  if (!error.empty()) return false;
  out = c;
  return true;
}

Calibration defaultCalibration(const int8_t (&pins)[kJointCount]) {
  Calibration c;
  for (int i = 0; i < kJointCount; ++i) c.joints[i].pin = pins[i];
  return c;
}

bool editCalibration(Calibration& calibration, int joint, const char* field, float value, std::string& error) {
  if (joint < 0 || joint >= kJointCount || !std::isfinite(value)) {
    error = "Unbekanntes Gelenk oder ungueltiger Wert";
    return false;
  }
  Calibration next = calibration;
  auto& c = next.joints[joint];
  const bool confirm = !std::strcmp(field, "ok");
  if (!std::strcmp(field, "pin")) c.pin = static_cast<int8_t>(std::clamp(value, -1.0f, 100.0f));
  else if (!std::strcmp(field, "dir")) c.direction = value < 0 ? -1 : 1;
  else if (!std::strcmp(field, "trim")) c.trimDeg = value;
  else if (!std::strcmp(field, "scale")) c.usPerDeg = value;
  else if (!confirm) {
    error = "Unbekanntes Feld";
    return false;
  }
  c.confirmed = confirm;
  error = next.problem();
  if (!error.empty()) return false;
  calibration = next;
  return true;
}

}  // namespace servo
