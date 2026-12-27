// Pins je Board-Version (Waveshare ESP32-S3-Touch-AMOLED-1.64). Quelle: CLAUDE.md, Abschnitt Hardware.
#pragma once
#include <cstdint>

namespace board {

constexpr int8_t kNotConnected = -1;

struct Pins {
  int8_t lcdCs, lcdClk, lcdD0, lcdD1, lcdD2, lcdD3, lcdReset, lcdTe;
  int8_t i2cSda, i2cScl;
  int8_t touchInt, imuInt1, imuInt2;
  int8_t sdCs, sdMosi, sdMiso, sdClk;
  int8_t batteryAdc, bootButton;
};

constexpr Pins kPinsV10 = {9,  10, 11, 12, 13, 14, 21, kNotConnected, 47, 48, kNotConnected, 46, kNotConnected,
                           38, 39, 40, 41, 4,  0};
constexpr Pins kPinsV11 = {46, 10, 11, 12, 13, 14, 21, 45, 47, 48, 18, 9, 17, 38, 39, 40, 41, 4, 0};

// Vorschlag ab Werk, später in der Kalibrierung änderbar. Reihenfolge LF, RF, LR, RR, je Hüfte und Heben.
constexpr int8_t kDefaultServoPins[8] = {1, 2, 5, 6, 7, 8, 15, 16};

constexpr uint8_t kI2cAddrTouch = 0x38;
constexpr uint8_t kI2cAddrEyes = 0x3C;
constexpr uint8_t kI2cAddrEyesAlt = 0x3D;  // manche Module, je nach Lötbrücke
constexpr uint8_t kI2cAddrImu = 0x6B;

// Einbaulage des Lagesensors gegenüber dem Display (USB unten), am Board ermittelt.
constexpr float kImuClockwiseDeg = 90.0f;

constexpr int16_t kLcdWidthPx = 280;
constexpr int16_t kLcdHeightPx = 456;
constexpr int16_t kLcdColumnOffsetPx = 20;

#if defined(BOARD_REV)
#if BOARD_REV == 10
constexpr Pins kPins = kPinsV10;
#elif BOARD_REV == 11
constexpr Pins kPins = kPinsV11;
#else
#error "BOARD_REV muss 10 oder 11 sein"
#endif
#endif

}  // namespace board
