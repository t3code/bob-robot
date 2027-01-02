// Einziger Besitzer des I2C-Busses: Touch, IMU und Augen-OLED. Andere Tasks lesen nur Momentaufnahmen.
#pragma once
#include <cstdint>

#include "attitude.h"
#include "eyes.h"

namespace i2c_task {

struct Snapshot {
  bool touchFound, imuFound, oledFound;
  bool touching;
  int16_t touchXPx, touchYPx;
  sense::Vec3f accelG, gyroDps, up;
  float rollDeg, pitchDeg;
  // Zähler seit dem Start
  uint32_t imuReads, imuErrors, oledFrames, oledErrors, touchReads, touchNoReply;
  uint32_t touchDowns;  // jede neue Berührung, damit auch ganz kurze Tipper nicht zwischen zwei Bildern verloren gehen
  uint32_t worstImuGapUs;  // größter Abstand seit der letzten Abfrage mit resetWorst
};

void begin();  // nach dem Display-Reset aufrufen
Snapshot snapshot(bool resetWorst = false);
void requestTouchInfo();  // Register des Touch-Chips auf der Konsole
void requestScan();  // Fehlersuche: Adressen auf der Konsole ausgeben, nur in RUHE

// Augen von außen, aus jedem Task.
void chooseExpression(int index);                       // bleibt, -1 = selbst entscheiden
void flashExpression(eyes::Expression e, uint32_t ms);  // nur kurz
void setEyeRaise(int px);                               // Augenhöhe im Fenster, 0 = Displaymitte
void look(float x, float y);                            // Blick lenken, gilt eine Sekunde

}  // namespace i2c_task
