// Oberfläche auf dem AMOLED: ein Status-Screen und eine Seite MEHR, NOT-HALT immer sichtbar. Läuft als eigener Task.
#pragma once
#include <cstdint>

namespace cockpit {

struct Stats {
  float fps;            // seit der letzten Abfrage
  uint32_t worstFrameUs;
  uint32_t modelUs;  // letztes Drahtmodell
  const char* light;  // hell, gedimmt oder aus
  uint32_t shortTaps;  // kürzer als ein Bild
};

void begin(bool brownout);  // nach displayPanelBegin(), startet den Task
bool kidsLock();
Stats stats();

// Fernbedienung für Tests über USB, aus jedem Task.
void requestPage(int page);
void requestScreenshot();
void injectTouch(int x0Px, int y0Px, int x1Px, int y1Px, uint32_t durationMs);

}  // namespace cockpit
