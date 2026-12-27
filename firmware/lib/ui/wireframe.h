// Drahtmodell von BOB: Pose -> Linien im Bild. Reines C++, zeichnet in einen RGB565-Puffer.
#pragma once
#include <cstdint>

#include "motion.h"

namespace ui {

struct Point3 {
  float x, y, z;  // mm im Körpersystem
};

Point3 solePoint(motion::Leg leg, const motion::LegAngles& angles);  // für den Abgleich mit der Kinematik

struct WireframeStyle {
  uint16_t background, body, leg, swingLeg, ground;
};

class Wireframe {
 public:
  Wireframe(uint16_t* pixels, int widthPx, int heightPx) : pixels_(pixels), width_(widthPx), height_(heightPx) {}
  // Kamera schräg von vorn oben. travelMm verschiebt das Bodenraster, damit man das Laufen sieht.
  // Der Boden bleibt waagerecht, das Modell neigt sich: roll > 0 linke Seite hoch, pitch > 0 Nase hoch.
  void draw(const motion::Pose& pose, float travelMm, const WireframeStyle& style, float rollDeg = 0, float pitchDeg = 0);

 private:
  struct Pixel {
    int x, y;
  };
  Pixel project(const Point3& p) const;
  Point3 tilt(const Point3& p) const;
  void line(Pixel a, Pixel b, uint16_t color);

  uint16_t* pixels_;
  int width_, height_;
  float groundZ_ = 0;
  float cosRoll_ = 1, sinRoll_ = 0, cosPitch_ = 1, sinPitch_ = 0;
};

}  // namespace ui
