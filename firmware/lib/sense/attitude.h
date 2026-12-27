// Lage aus Beschleunigung und Drehrate: gefilterter Schwerkraftvektor im Sensorsystem. Reines C++.
#pragma once

namespace sense {

struct Vec3f {
  float x = 0, y = 0, z = 0;
};

// Dreht einen Messwert in der Bildebene (x rechts, y oben) im Uhrzeigersinn, zum Ausgleich der Einbaulage.
Vec3f rotateClockwise(const Vec3f& v, float deg);

// Nullfehler des Gyros: Mittelwert über ein Zeitfenster, in dem sich nichts bewegt hat.
class GyroBias {
 public:
  Vec3f correct(const Vec3f& gyroDps);
  bool known() const { return known_; }

 private:
  Vec3f bias_, sum_, min_, max_;
  int count_ = 0;
  bool known_ = false;
};

class Attitude {
 public:
  void update(const Vec3f& accelG, const Vec3f& gyroDps, float dtS);
  Vec3f up() const { return up_; }  // Einheitsvektor nach oben im Sensorsystem
  float rollDeg() const;            // Drehung um x
  float pitchDeg() const;           // Drehung um y

 private:
  Vec3f up_{0, 0, 1};
  bool started_ = false;
};

// Roll und Nick des Roboters aus dem Vektor nach oben, bezogen auf die Nulllage.
// Annahme: Der USB-Anschluss des Displays zeigt nach hinten. Bild-y ist dann vorn, Bild-x rechts.
struct BodyAttitude {
  float rollDeg;   // > 0: linke Seite hoch
  float pitchDeg;  // > 0: Nase hoch
};
BodyAttitude bodyAttitude(const Vec3f& up, const Vec3f& level);

}  // namespace sense
