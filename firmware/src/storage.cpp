#include "storage.h"

#include "eyes.h"

#include <Preferences.h>
#include <esp_random.h>

#include "board.h"

namespace {
constexpr const char* kNamespace = "bob";
}

namespace storage {

servo::Calibration loadCalibration() {
  servo::Calibration calibration = servo::defaultCalibration(board::kDefaultServoPins);
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) return calibration;
  const String json = prefs.isKey("cal") ? prefs.getString("cal") : String();
  prefs.end();
  std::string error;
  if (json.length() && !servo::Calibration::fromJson(json.c_str(), calibration, error))
    Serial.printf("Gespeicherte Kalibrierung verworfen: %s\n", error.c_str());
  return calibration;
}

bool saveCalibration(const servo::Calibration& calibration) {
  const std::string json = calibration.toJson();
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return false;
  const bool ok = prefs.putString("cal", json.c_str()) == json.size();
  prefs.end();
  return ok;
}

motion::Pose loadPose() {
  motion::Pose pose;
  pose.fill({0, motion::kRestLiftDeg});
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) return pose;
  motion::Pose stored;
  if (prefs.isKey("pose") && prefs.getBytes("pose", &stored, sizeof(stored)) == sizeof(stored)) pose = stored;
  prefs.end();
  return motion::limit(pose);
}

sense::Vec3f loadLevel() {
  sense::Vec3f up{0, 0, 1};
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) return up;
  sense::Vec3f stored;
  if (prefs.isKey("level") && prefs.getBytes("level", &stored, sizeof(stored)) == sizeof(stored)) up = stored;
  prefs.end();
  return up;
}

void saveLevel(const sense::Vec3f& up) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return;
  prefs.putBytes("level", &up, sizeof(up));
  prefs.end();
}

DisplaySettings loadDisplaySettings() {
  DisplaySettings settings;
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) return settings;
  if (prefs.isKey("bright")) settings.brightness = min<uint8_t>(prefs.getUChar("bright"), 4);
  if (prefs.isKey("flip")) settings.flipped = prefs.getBool("flip");
  if (prefs.isKey("kids")) settings.kids = prefs.getBool("kids");
  prefs.end();
  return settings;
}

void saveDisplaySettings(const DisplaySettings& settings) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return;
  prefs.putUChar("bright", settings.brightness);
  prefs.putBool("flip", settings.flipped);
  prefs.putBool("kids", settings.kids);
  prefs.end();
}

// Namen statt Nummern: So bleibt die Wahl richtig, wenn sich die Liste ändert.
brain::Style loadStyle() {
  brain::Style style;
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) return style;
  if (prefs.isKey("gait")) style.gait = motion::gaitIndex(prefs.getString("gait").c_str());
  if (prefs.isKey("mood")) style.mood = motion::moodIndex(prefs.getString("mood").c_str());
  if (prefs.isKey("amount")) style.amount = prefs.getFloat("amount");
  if (prefs.isKey("speed")) style.speed = prefs.getFloat("speed");
  prefs.end();
  return brain::checked(style);
}

void saveStyle(const brain::Style& wanted) {
  const brain::Style style = brain::checked(wanted);
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return;
  prefs.putString("gait", motion::kGaits[style.gait].id);
  prefs.putString("mood", motion::kMoods[style.mood].id);
  prefs.putFloat("amount", style.amount);
  prefs.putFloat("speed", style.speed);
  prefs.end();
}

int loadEyeRaisePx() {
  Preferences prefs;
  if (!prefs.begin(kNamespace, true)) return eyes::kDefaultRaisePx;
  const int px = prefs.isKey("eyeraise") ? prefs.getUChar("eyeraise") : eyes::kDefaultRaisePx;
  prefs.end();
  return px <= eyes::kMaxRaisePx ? px : eyes::kDefaultRaisePx;
}

void saveEyeRaisePx(int px) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return;
  prefs.putUChar("eyeraise", static_cast<uint8_t>(px));
  prefs.end();
}

String wifiPassword() {
  constexpr char kAlphabet[] = "abcdefghjkmnpqrstuvwxyz23456789";  // ohne verwechselbare Zeichen
  constexpr int kLength = 10;
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return String();
  String password = prefs.isKey("wifipw") ? prefs.getString("wifipw") : String();
  if (password.length() != kLength) {
    password = "";
    for (int i = 0; i < kLength; ++i) password += kAlphabet[esp_random() % (sizeof(kAlphabet) - 1)];
    prefs.putString("wifipw", password);
  }
  prefs.end();
  return password;
}

void savePose(const motion::Pose& pose) {
  Preferences prefs;
  if (!prefs.begin(kNamespace, false)) return;
  prefs.putBytes("pose", &pose, sizeof(pose));
  prefs.end();
}

}  // namespace storage
