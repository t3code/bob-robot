// Augen-Engine: Ausdrücke als Zahlen statt Bitmaps, weich überblendet, mit Blinzeln und Blicksprüngen.
// Zeichnet ein 1-Bit-Bild für das OLED. Reines C++ ohne Heap.
#pragma once
#include <array>
#include <cstdint>

#include "expressions.h"

namespace eyes {

constexpr int kWidthPx = 128;
constexpr int kHeightPx = 64;
constexpr int kPages = kHeightPx / 8;
constexpr int kVisibleHeightPx = 62;   // die untersten zwei Zeilen verdeckt das Gehäuse
constexpr int kDefaultRaisePx = 5;     // Modul sitzt 1 mm tiefer als die Fenstermitte
constexpr int kMaxRaisePx = 10;

struct Face {
  Expression expression = Expression::Neutral;
  float gazeX = 0, gazeY = 0;  // -1..1, im Bild nach rechts und nach unten
};

// Ein Auge: abgerundetes Rechteck, von schrägen oder gewölbten Lidern beschnitten.
struct EyeShape {
  float centerXPx, centerYPx, widthPx, heightPx, radiusPx;
  float lidTop, lidTopSlope;        // 0 offen .. 1 zu. Schräge: innen tiefer (+, wütend), außen tiefer (-, traurig)
  float lidBottom, lidBottomCurve;  // Wölbung nach oben ergibt lachende Bögen
  float pupilPx;                    // Halbmesser der dunklen Pupille, 0 = keine
};

// Formen, die kein Rechteck sind. Gewechselt wird im geschlossenen Zustand.
enum class Symbol : uint8_t { None, Heart, Spiral, Cross, Visor, Loading, Battery, Search };

struct Picture {
  EyeShape left, right;  // im Bild links und rechts
  Symbol symbol = Symbol::None;
  float open = 1;        // Symbole: 0 zu .. 1 offen
  float gazeXPx = 0, gazeYPx = 0;
  float shiftXPx = 0, shiftYPx = 0;  // langsames Wandern gegen Einbrennen
  float centerYPx = kHeightPx / 2;
  uint32_t timeMs = 0;
};

class Animator {
 public:
  explicit Animator(uint32_t seed = 1) : random_(seed ? seed : 1) {}
  Picture update(uint32_t nowMs, const Face& face);
  void setRaise(int px) { raisePx_ = px < 0 ? 0 : px > kMaxRaisePx ? kMaxRaisePx : px; }

 private:
  uint32_t randomBelow(uint32_t limit);
  float blink(uint32_t nowMs);
  void glance(uint32_t nowMs, const Face& face);

  uint32_t random_;
  uint32_t nextBlinkMs_ = 2000, nextGlanceMs_ = 1500, lastMs_ = 0;
  float gazeX_ = 0, gazeY_ = 0, glanceX_ = 0, glanceY_ = 0;
  EyeShape left_{}, right_{};
  Symbol symbol_ = Symbol::None;
  float symbolOpen_ = 1;
  bool started_ = false;
  int raisePx_ = kDefaultRaisePx;
};

struct ColumnRange {
  int first, last;  // last < first: nichts geändert
  bool empty() const { return last < first; }
};

// Speicheraufbau wie im SSD1306: 8 Pages zu 128 Bytes, Bit 0 oben.
class Frame {
 public:
  void clear();
  void draw(const Picture& picture);
  bool pixel(int x, int y) const;
  const uint8_t* page(int page) const { return pages_[page].data(); }
  uint8_t* page(int page) { return pages_[page].data(); }
  ColumnRange changedColumns(const Frame& shown, int page) const;

 private:
  void set(int x, int y) {
    if (x >= 0 && x < kWidthPx && y >= 0 && y < kVisibleHeightPx) pages_[y / 8][x] |= 1 << (y % 8);
  }
  void fillEye(const EyeShape& eye, bool innerIsRight, float shiftXPx, float shiftYPx, float pupilXPx, float pupilYPx);
  template <typename Inside>
  void fill(float x0, float y0, float x1, float y1, Inside inside);
  void line(float x0, float y0, float x1, float y1, float thicknessPx);
  void drawSymbol(const Picture& picture);

  std::array<std::array<uint8_t, kWidthPx>, kPages> pages_{};
};

int expressionIndex(const char* name);  // -1: unbekannt

}  // namespace eyes
