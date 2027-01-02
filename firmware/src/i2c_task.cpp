#include "i2c_task.h"

#include <Arduino.h>
#include <Wire.h>

#include "board.h"
#include "face.h"
#include "motion_task.h"
#include "storage.h"

namespace {

constexpr uint32_t kBusHz = 400000;
constexpr uint16_t kBusTimeoutMs = 10;
constexpr uint32_t kImuPeriodUs = 10000;
constexpr uint32_t kTouchPeriodMs = 15;
constexpr uint32_t kTouchReleaseMs = 80;
constexpr uint32_t kTouchWakePeriodMs = 200;
constexpr uint32_t kEyesPeriodMs = 33;
constexpr uint32_t kProbePeriodMs = 2000;
constexpr int kMaxImuFailures = 5;
constexpr uint32_t kImuStartTimeoutMs = 500;

constexpr uint32_t kLookHoldMs = 1000;
constexpr uint8_t kOledContrast = 0x08;  // Helligkeit der Augen, 0..255 (bis 26.12.2026: 0x8F)

struct EyeRequest {
  int chosen = -1, flash = -1;
  uint32_t flashUntilMs = 0, lookUntilMs = 0;
  float lookX = 0, lookY = 0;
};

i2c_task::Snapshot state{};
EyeRequest eyeRequest;       // geschützt durch stateLock
portMUX_TYPE stateLock = portMUX_INITIALIZER_UNLOCKED;
volatile bool touchEdge = false;
volatile bool scanRequested = false;
volatile bool touchInfoRequested = false;
volatile int eyeRaisePx = eyes::kDefaultRaisePx;
uint8_t oledAddress = board::kI2cAddrEyes;  // nur im I2C-Task benutzt

void IRAM_ATTR onTouchEdge() { touchEdge = true; }

bool probe(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

bool writeRegister(uint8_t address, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool readRegisters(uint8_t address, uint8_t reg, uint8_t* data, uint8_t count) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(address, count) != count) return false;
  for (uint8_t i = 0; i < count; ++i) data[i] = Wire.read();
  return true;
}

// --- IMU QMI8658 ---
constexpr float kAccelLsbPerG = 8192;   // ±4 g
constexpr float kGyroLsbPerDps = 64;    // ±512 °/s

bool imuBegin() {
  uint8_t id = 0;
  if (!readRegisters(board::kI2cAddrImu, 0x00, &id, 1) || id != 0x05) return false;
  writeRegister(board::kI2cAddrImu, 0x60, 0xB0);  // Neustart, wird nicht immer quittiert
  vTaskDelay(pdMS_TO_TICKS(30));
  const bool configured =
      writeRegister(board::kI2cAddrImu, 0x02, 0x40) &&  // CTRL1: Adresse zählt hoch, Little Endian
      writeRegister(board::kI2cAddrImu, 0x03, 0x15) &&  // CTRL2: ±4 g, 250 Hz
      writeRegister(board::kI2cAddrImu, 0x04, 0x55) &&  // CTRL3: ±512 °/s, 250 Hz
      writeRegister(board::kI2cAddrImu, 0x06, 0x11) &&  // CTRL5: Tiefpass für beide
      writeRegister(board::kI2cAddrImu, 0x08, 0x03);    // CTRL7: beide an
  if (!configured) return false;
  // Der Gyro braucht nach dem Einschalten eine Weile, bis dahin stehen nur Nullen in den Registern.
  const uint32_t startMs = millis();
  uint8_t status = 0;
  while (millis() - startMs < kImuStartTimeoutMs) {
    vTaskDelay(pdMS_TO_TICKS(5));
    if (readRegisters(board::kI2cAddrImu, 0x2E, &status, 1) && (status & 0x03) == 0x03) return true;
  }
  return false;
}

bool imuRead(sense::Vec3f& accelG, sense::Vec3f& gyroDps) {
  uint8_t b[12];
  if (!readRegisters(board::kI2cAddrImu, 0x35, b, sizeof(b))) return false;
  int16_t v[6];
  bool allZero = true;
  for (int i = 0; i < 6; ++i) {
    v[i] = static_cast<int16_t>(b[2 * i] | b[2 * i + 1] << 8);
    if (i < 3 && v[i] != 0) allZero = false;
  }
  if (allZero) return false;  // wegen der Schwerkraft unmöglich, also Sensorausfall
  accelG = {v[0] / kAccelLsbPerG, v[1] / kAccelLsbPerG, v[2] / kAccelLsbPerG};
  gyroDps = {v[3] / kGyroLsbPerDps, v[4] / kGyroLsbPerDps, v[5] / kGyroLsbPerDps};
  return true;
}

// Sucht alle Adressen ab, danach noch einmal mit vertauschten Leitungen, um einen Verdrahtungsfehler zu finden.
void scanPins(const char* label, int8_t sda, int8_t scl) {
  constexpr uint32_t kScanHz = 100000;
  Wire.end();
  Wire.begin(sda, scl, kScanHz);
  Serial.printf("I2C-Scan %s:", label);
  int found = 0;
  for (uint8_t address = 0x08; address < 0x78; ++address) {
    if (!probe(address)) continue;
    Serial.printf(" 0x%02X", address);
    ++found;
  }
  Serial.println(found ? "" : " nichts");
}

void scanBus() {
  scanPins("normal", board::kPins.i2cSda, board::kPins.i2cScl);
  scanPins("SDA/SCL vertauscht", board::kPins.i2cScl, board::kPins.i2cSda);
  Wire.end();
  Wire.begin(board::kPins.i2cSda, board::kPins.i2cScl, kBusHz);
}

// Ab Werk schläft der FT3168 nach 10 s ohne Berührung ein, dann wirken Tasten träge. Am Board gemessen (30.12.2026):
// 0x86 (Schlaf abschalten) wirkt nicht, 0x87 (Sekunden bis zum Schlaf) schon. Schläft er, lehnt er Befehle ab, wacht
// durch 0xA5 = 0 aber nach kurzer Zeit auf. Liefert false, solange er schläft.
bool touchKeepAwake() {
  return writeRegister(board::kI2cAddrTouch, 0xA5, 0x00) && writeRegister(board::kI2cAddrTouch, 0x87, 0xFF);
}

// Einstellungen des FT3168 zeigen. Schläft er, antwortet er nicht.
void printTouchRegisters() {
  for (int reg = 0x80; reg < 0xB0; ++reg) {
    if (reg % 16 == 0) Serial.printf("%sTouch 0x%02X:", reg > 0x80 ? "\n" : "", reg);
    uint8_t value = 0;
    if (readRegisters(board::kI2cAddrTouch, reg, &value, 1)) Serial.printf(" %02X", value);
    else Serial.print(" --");
  }
  Serial.println();
}

// --- Augen-OLED SSD1306 ---
bool oledCommands(const uint8_t* commands, size_t count) {
  Wire.beginTransmission(oledAddress);
  Wire.write(0x00);
  Wire.write(commands, count);
  return Wire.endTransmission() == 0;
}

bool oledBegin() {
  // A0 und C0: Bild um 180 Grad gedreht, weil das OLED kopfüber steckt.
  constexpr uint8_t kInit[] = {0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14, 0x20, 0x00, 0xA0,
                               0xC0, 0xDA, 0x12, 0x81, kOledContrast, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0x2E, 0xAF};
  return oledCommands(kInit, sizeof(kInit));
}

bool oledSend(int page, const eyes::ColumnRange& range, const uint8_t* pageData) {
  const uint8_t window[] = {0x21, static_cast<uint8_t>(range.first), static_cast<uint8_t>(range.last),
                            0x22, static_cast<uint8_t>(page),        static_cast<uint8_t>(page)};
  if (!oledCommands(window, sizeof(window))) return false;
  Wire.beginTransmission(oledAddress);
  Wire.write(0x40);
  Wire.write(pageData + range.first, range.last - range.first + 1);
  return Wire.endTransmission() == 0;
}

template <typename F>
void updateState(F change) {
  portENTER_CRITICAL(&stateLock);
  change(state);
  portEXIT_CRITICAL(&stateLock);
}

brain::FaceInput faceInput(uint32_t nowMs) {
  const auto m = motion_task::snapshot();
  EyeRequest r;
  portENTER_CRITICAL(&stateLock);
  if (eyeRequest.flash >= 0 && static_cast<int32_t>(nowMs - eyeRequest.flashUntilMs) >= 0) eyeRequest.flash = -1;
  r = eyeRequest;
  portEXIT_CRITICAL(&stateLock);
  brain::FaceInput in;
  in.state = m.state;
  in.stateTimeS = m.stateTimeS;
  in.mode = m.mode;
  in.drive = m.drive;
  in.gesture = m.gesture;
  in.gestureTimeS = m.gestureTimeS;
  in.mood = m.style.amount > 0 ? m.style.mood : motion::kMoodOff;
  in.moodLeft = m.gazeLeft;
  in.moodUp = m.gazeUp;
  const int wanted = r.flash >= 0 ? r.flash : r.chosen;
  in.chosen = wanted >= 0;
  if (in.chosen) in.chosenExpression = static_cast<eyes::Expression>(wanted);
  in.looking = static_cast<int32_t>(r.lookUntilMs - nowMs) > 0;
  in.lookX = r.lookX;
  in.lookY = r.lookY;
  return in;
}

void run(void*) {
  constexpr bool kHasTouchInt = board::kPins.touchInt != board::kNotConnected;
  sense::Attitude attitude;
  sense::GyroBias gyroBias;
  eyes::Animator animator(esp_random());
  eyes::Frame wanted, shown;
  bool touchFound = false, imuFound = false, oledFound = false, touching = false;
  float gazeX = 0, gazeY = 0;
  int imuFailures = 0, nextPage = eyes::kPages;
  uint32_t lastImuUs = 0, nextImuUs = 0, lastTouchMs = 0, lastContactMs = 0, lastEyesMs = 0, lastProbeMs = 0;
  bool firstProbe = true, touchAwake = false;
  uint32_t lastWakeMs = 0;

  for (;;) {
    vTaskDelay(1);
    const uint32_t nowMs = millis();

    if (scanRequested) {
      scanRequested = false;
      scanBus();
    }

    if (touchInfoRequested) {
      touchInfoRequested = false;
      printTouchRegisters();
    }

    // Fehlende Teilnehmer regelmäßig suchen, damit ein Wackelkontakt keinen Neustart braucht.
    if (firstProbe || nowMs - lastProbeMs >= kProbePeriodMs) {
      firstProbe = false;
      lastProbeMs = nowMs;
      if (!touchFound) touchFound = writeRegister(board::kI2cAddrTouch, 0x00, 0x00);
      if (!imuFound && imuBegin()) {
        imuFound = true;
        imuFailures = 0;
        lastImuUs = micros();
        nextImuUs = lastImuUs + kImuPeriodUs;
      }
      if (!oledFound) oledAddress = probe(board::kI2cAddrEyes) ? board::kI2cAddrEyes : board::kI2cAddrEyesAlt;
      if (!oledFound && probe(oledAddress) && oledBegin()) {
        oledFound = true;
        for (int p = 0; p < eyes::kPages; ++p)  // unbekannter Inhalt: alles als geändert markieren
          for (int x = 0; x < eyes::kWidthPx; ++x) shown.page(p)[x] = ~wanted.page(p)[x];
        nextPage = 0;
      }
      updateState([&](auto& s) {
        s.touchFound = touchFound;
        s.imuFound = imuFound;
        s.oledFound = oledFound;
      });
    }

    if (touchFound && !touching && nowMs - lastWakeMs >= (touchAwake ? kProbePeriodMs : kTouchWakePeriodMs)) {
      lastWakeMs = nowMs;
      touchAwake = touchKeepAwake();
    }

    const uint32_t nowUs = micros();
    if (imuFound && static_cast<int32_t>(nowUs - nextImuUs) >= 0) {
      const uint32_t gapUs = nowUs - lastImuUs;
      lastImuUs = nowUs;
      nextImuUs += kImuPeriodUs;
      if (static_cast<int32_t>(nowUs - nextImuUs) >= 0) nextImuUs = nowUs + kImuPeriodUs;  // Rückstand nicht aufholen
      sense::Vec3f accel, gyro;
      if (imuRead(accel, gyro)) {
        imuFailures = 0;
        accel = sense::rotateClockwise(accel, board::kImuClockwiseDeg);
        gyro = sense::rotateClockwise(gyroBias.correct(gyro), board::kImuClockwiseDeg);
        attitude.update(accel, gyro, gapUs * 1e-6f);
        updateState([&](auto& s) {
          s.accelG = accel;
          s.gyroDps = gyro;
          s.up = attitude.up();
          s.rollDeg = attitude.rollDeg();
          s.pitchDeg = attitude.pitchDeg();
          ++s.imuReads;
          if (gapUs > s.worstImuGapUs) s.worstImuGapUs = gapUs;
        });
      } else {
        if (++imuFailures >= kMaxImuFailures) imuFound = false;
        updateState([&](auto& s) {
          ++s.imuErrors;
          s.imuFound = imuFound;
        });
      }
    }

    // Im Ruhemodus antwortet der FT3168 nicht. Mit INT deshalb nur lesen, wenn die Leitung etwas meldet.
    const bool touchDue = nowMs - lastTouchMs >= kTouchPeriodMs && (!kHasTouchInt || touching || touchEdge || digitalRead(board::kPins.touchInt) == LOW);
    if (touchFound && touchDue) {
      lastTouchMs = nowMs;
      touchEdge = false;
      uint8_t b[5];
      const bool answered = readRegisters(board::kI2cAddrTouch, 0x02, b, sizeof(b));
      const bool contact = answered && (b[0] & 0x0F) > 0 && (b[0] & 0x0F) <= 2;
      if (contact) lastContactMs = nowMs;
      const bool down = contact && !touching;
      touching = contact || (!answered && touching && nowMs - lastContactMs < kTouchReleaseMs);
      updateState([&](auto& s) {
        ++s.touchReads;
        if (!answered) ++s.touchNoReply;
        s.touching = touching;
        if (down) ++s.touchDowns;
        if (contact) {
          s.touchXPx = (b[1] & 0x0F) << 8 | b[2];
          s.touchYPx = (b[3] & 0x0F) << 8 | b[4];
        }
      });
      if (contact) {
        gazeX = 2.0f * ((b[1] & 0x0F) << 8 | b[2]) / board::kLcdWidthPx - 1;
        gazeY = 2.0f * ((b[3] & 0x0F) << 8 | b[4]) / board::kLcdHeightPx - 1;
      }
    }

    // Neues Augenbild erst, wenn das vorige ganz übertragen ist. Je Durchlauf höchstens eine Page (rund 3 ms).
    if (nextPage >= eyes::kPages && nowMs - lastEyesMs >= kEyesPeriodMs) {
      lastEyesMs = nowMs;
      brain::FaceInput in = faceInput(nowMs);
      in.touching = touching;
      in.touchX = gazeX;
      in.touchY = gazeY;
      animator.setRaise(eyeRaisePx);
      wanted.draw(animator.update(nowMs, brain::faceFor(in)));
      if (oledFound) nextPage = 0;
    }
    while (oledFound && nextPage < eyes::kPages) {
      const int page = nextPage++;
      const eyes::ColumnRange range = wanted.changedColumns(shown, page);
      const bool ok = range.empty() || oledSend(page, range, wanted.page(page));
      if (ok) {
        memcpy(shown.page(page), wanted.page(page), eyes::kWidthPx);
      } else {
        oledFound = false;
        nextPage = eyes::kPages;
      }
      updateState([&](auto& s) {
        s.oledFound = oledFound;
        if (!ok) ++s.oledErrors;
        if (ok && nextPage == eyes::kPages) ++s.oledFrames;
      });
      if (!range.empty()) break;
    }
  }
}

}  // namespace

namespace i2c_task {

void begin() {
  eyeRaisePx = storage::loadEyeRaisePx();
  Wire.setBufferSize(eyes::kWidthPx + 8);
  Wire.begin(board::kPins.i2cSda, board::kPins.i2cScl, kBusHz);
  Wire.setTimeOut(kBusTimeoutMs);
  if (board::kPins.touchInt != board::kNotConnected) {
    pinMode(board::kPins.touchInt, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(board::kPins.touchInt), onTouchEdge, FALLING);
  }
  xTaskCreatePinnedToCore(run, "i2c", 8192, nullptr, 3, nullptr, 1);
}

void setEyeRaise(int px) { eyeRaisePx = px; }

void requestScan() { scanRequested = true; }
void requestTouchInfo() { touchInfoRequested = true; }

void chooseExpression(int index) {
  updateState([&](auto&) { eyeRequest.chosen = index < eyes::kExpressionCount ? index : -1; });
}

void flashExpression(eyes::Expression e, uint32_t ms) {
  updateState([&](auto&) {
    eyeRequest.flash = static_cast<int>(e);
    eyeRequest.flashUntilMs = millis() + ms;
  });
}

void look(float x, float y) {
  updateState([&](auto&) {
    eyeRequest.lookX = x;
    eyeRequest.lookY = y;
    eyeRequest.lookUntilMs = millis() + kLookHoldMs;
  });
}

Snapshot snapshot(bool resetWorst) {
  portENTER_CRITICAL(&stateLock);
  const Snapshot copy = state;
  if (resetWorst) state.worstImuGapUs = 0;
  portEXIT_CRITICAL(&stateLock);
  return copy;
}

}  // namespace i2c_task
