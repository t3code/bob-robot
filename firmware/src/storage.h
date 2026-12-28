// Dauerhafte Werte im NVS: Kalibrierung und letzte Pose.
#pragma once
#include <WString.h>

#include "attitude.h"
#include "brain.h"
#include "calibration.h"

namespace storage {
servo::Calibration loadCalibration();  // Werkseinstellung (unbestätigt), wenn nichts Gültiges gespeichert ist
bool saveCalibration(const servo::Calibration& calibration);
motion::Pose loadPose();
void savePose(const motion::Pose& pose);
sense::Vec3f loadLevel();  // Lage des Sensors auf ebenem Boden
void saveLevel(const sense::Vec3f& up);
struct DisplaySettings {
  uint8_t brightness = 3;  // Stufe 0..4
  bool flipped = false;
  bool kids = false;
};
DisplaySettings loadDisplaySettings();
void saveDisplaySettings(const DisplaySettings& settings);
brain::Style loadStyle();
void saveStyle(const brain::Style& style);
int loadEyeRaisePx();  // so viele Pixel sitzen die Augen über der Displaymitte
void saveEyeRaisePx(int px);
String wifiPassword();  // beim ersten Aufruf erzeugt. WLAN muss laufen, sonst fehlt dem Zufall die Rauschquelle
}  // namespace storage
