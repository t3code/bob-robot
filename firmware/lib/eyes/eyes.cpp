#include "eyes.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace eyes {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kEyeOffsetXPx = 25;
constexpr float kGazeRangeXPx = 14, kGazeRangeYPx = 8;
constexpr float kClosedHeightPx = 3;
constexpr uint32_t kBlinkMs = 180;
constexpr float kGazeTimeConstantMs = 60, kShapeTimeConstantMs = 70;
constexpr float kSymbolFadeMs = 110;
constexpr uint32_t kWanderPeriodMs = 45000;

struct Look {
  float widthPx, heightPx, radiusPx;
  float lidTop, lidTopSlope, lidBottom, lidBottomCurve, pupilPx;
  float offsetYPx;
};

constexpr Look kNeutral = {34, 40, 10, 0, 0, 0, 0, 0, 0};
constexpr Look kClosed = {34, kClosedHeightPx, 1.5f, 0, 0, 0, 0, 0, 6};

Look lookFor(Expression e, bool left) {
  switch (e) {
    case Expression::Happy: return {36, 38, 12, 0, 0, 0.3f, 0.25f, 0, 0};
    case Expression::Delighted: return {38, 34, 16, 0, 0, 0.45f, 0.75f, 0, 2};
    case Expression::Sad: return {32, 34, 10, 0.2f, -0.5f, 0, 0, 0, 3};
    case Expression::Angry: return {36, 34, 8, 0.2f, 0.55f, 0, 0, 0, 0};
    case Expression::Suspicious: return left ? Look{36, 34, 8, 0.4f, 0, 0.25f, 0, 0, 0} : Look{36, 34, 8, 0.25f, 0.1f, 0.15f, 0, 0, 0};
    case Expression::Surprised: return {40, 50, 19, 0, 0, 0, 0, 6, 0};
    case Expression::Tired: return {34, 36, 10, 0.55f, -0.12f, 0, 0, 0, 2};
    case Expression::Sleeping: return kClosed;
    // Das linke Auge des Roboters liegt im Bild rechts.
    case Expression::WinkLeft: return left ? Look{36, 38, 12, 0, 0, 0.2f, 0.2f, 0, 0} : kClosed;
    case Expression::WinkRight: return left ? kClosed : Look{36, 38, 12, 0, 0, 0.2f, 0.2f, 0, 0};
    default: return kNeutral;
  }
}

Symbol symbolFor(Expression e) {
  switch (e) {
    case Expression::Love: return Symbol::Heart;
    case Expression::Dizzy: return Symbol::Spiral;
    case Expression::Crossed: return Symbol::Cross;
    case Expression::Cool: return Symbol::Visor;
    case Expression::Loading: return Symbol::Loading;
    case Expression::BatteryLow: return Symbol::Battery;
    case Expression::Searching: return Symbol::Search;
    default: return Symbol::None;
  }
}

bool replacesEyes(Symbol s) { return s != Symbol::None; }

float unit(float v) { return std::isfinite(v) ? std::clamp(v, -1.0f, 1.0f) : 0; }

}  // namespace

int expressionIndex(const char* name) {
  for (int i = 0; name && i < kExpressionCount; ++i)
    if (!strcmp(name, kExpressionNames[i])) return i;
  return -1;
}

uint32_t Animator::randomBelow(uint32_t limit) {
  random_ ^= random_ << 13;
  random_ ^= random_ >> 17;
  random_ ^= random_ << 5;
  return random_ % limit;
}

float Animator::blink(uint32_t nowMs) {
  const int32_t ageMs = static_cast<int32_t>(nowMs - nextBlinkMs_);
  if (ageMs >= static_cast<int32_t>(kBlinkMs)) nextBlinkMs_ = nowMs + 2000 + randomBelow(4000);
  else if (ageMs >= 0) return std::fabs(2.0f * ageMs / kBlinkMs - 1);
  return 1;
}

// Kleine Blicksprünge, solange niemand den Blick lenkt.
void Animator::glance(uint32_t nowMs, const Face& face) {
  if (std::fabs(face.gazeX) + std::fabs(face.gazeY) > 0.05f) {
    glanceX_ = glanceY_ = 0;
    nextGlanceMs_ = nowMs + 1200;
  } else if (static_cast<int32_t>(nowMs - nextGlanceMs_) >= 0) {
    const bool center = randomBelow(3) == 0;
    glanceX_ = center ? 0 : (static_cast<int>(randomBelow(101)) - 50) * 0.01f;
    glanceY_ = center ? 0 : (static_cast<int>(randomBelow(61)) - 30) * 0.01f;
    nextGlanceMs_ = nowMs + 700 + randomBelow(2600);
  }
}

Picture Animator::update(uint32_t nowMs, const Face& face) {
  const float stepMs = static_cast<float>(std::min<uint32_t>(nowMs - lastMs_, 200));
  lastMs_ = nowMs;
  glance(nowMs, face);
  const float follow = 1 - std::exp(-stepMs / kGazeTimeConstantMs);
  gazeX_ += (unit(unit(face.gazeX) + glanceX_) - gazeX_) * follow;
  gazeY_ += (unit(unit(face.gazeY) + glanceY_) - gazeY_) * follow;
  const float lid = blink(nowMs);

  Picture picture;
  picture.timeMs = nowMs;
  picture.centerYPx = kHeightPx / 2 - raisePx_;
  picture.gazeXPx = gazeX_ * kGazeRangeXPx;
  picture.gazeYPx = gazeY_ * kGazeRangeYPx;
  const float wander = 2 * kPi * (nowMs % kWanderPeriodMs) / kWanderPeriodMs;
  picture.shiftXPx = std::round(1.4f * std::sin(wander));
  picture.shiftYPx = std::round(1.4f * std::cos(wander));

  const float morph = started_ ? 1 - std::exp(-stepMs / kShapeTimeConstantMs) : 1;
  started_ = true;
  for (int i = 0; i < 2; ++i) {
    const Look goal = lookFor(face.expression, i == 0);
    EyeShape& eye = i == 0 ? left_ : right_;
    const auto approach = [morph](float& value, float to) { value += (to - value) * morph; };
    approach(eye.widthPx, goal.widthPx);
    approach(eye.heightPx, goal.heightPx);
    approach(eye.radiusPx, goal.radiusPx);
    approach(eye.lidTop, goal.lidTop);
    approach(eye.lidTopSlope, goal.lidTopSlope);
    approach(eye.lidBottom, goal.lidBottom);
    approach(eye.lidBottomCurve, goal.lidBottomCurve);
    approach(eye.pupilPx, goal.pupilPx);
    approach(eye.centerYPx, goal.offsetYPx);
  }

  // Symbolwechsel: erst schließen, dann tauschen, dann öffnen.
  const Symbol wanted = symbolFor(face.expression);
  const float fade = stepMs / kSymbolFadeMs;
  if (symbol_ != wanted) {
    symbolOpen_ -= fade;
    if (symbolOpen_ <= 0) {
      symbol_ = wanted;
      symbolOpen_ = 0;
    }
  } else {
    symbolOpen_ = std::min(1.0f, symbolOpen_ + fade);
  }
  const bool closing = replacesEyes(symbol_) || replacesEyes(wanted);

  picture.symbol = symbol_;
  picture.open = symbolOpen_ * (symbol_ == Symbol::Heart || symbol_ == Symbol::Visor ? std::max(lid, 0.15f) : 1.0f);
  const float open = lid * (closing ? symbolOpen_ : 1);
  for (int i = 0; i < 2; ++i) {
    EyeShape eye = i == 0 ? left_ : right_;
    // Zum Blickrand hin wird das vordere Auge etwas größer, das wirkt räumlich.
    const float nearness = 1 + 0.08f * gazeX_ * (i == 0 ? -1 : 1);
    eye.widthPx *= nearness;
    eye.heightPx = std::max(kClosedHeightPx, eye.heightPx * nearness * open);
    eye.radiusPx = std::min({eye.radiusPx, eye.heightPx / 2, eye.widthPx / 2});
    const float halfPx = eye.heightPx / 2;
    eye.centerXPx = kWidthPx / 2 + picture.gazeXPx + (i == 0 ? -kEyeOffsetXPx : kEyeOffsetXPx);
    eye.centerYPx = std::clamp(picture.centerYPx + eye.centerYPx + picture.gazeYPx, halfPx + 2, kVisibleHeightPx - 1 - halfPx);
    (i == 0 ? picture.left : picture.right) = eye;
  }
  return picture;
}

void Frame::clear() {
  for (auto& page : pages_) page.fill(0);
}

bool Frame::pixel(int x, int y) const { return pages_[y / 8][x] >> (y % 8) & 1; }

template <typename Inside>
void Frame::fill(float x0, float y0, float x1, float y1, Inside inside) {
  const int left = std::max(0, static_cast<int>(std::floor(x0))), right = std::min(kWidthPx - 1, static_cast<int>(std::ceil(x1)));
  const int top = std::max(0, static_cast<int>(std::floor(y0))), bottom = std::min(kHeightPx - 1, static_cast<int>(std::ceil(y1)));
  for (int y = top; y <= bottom; ++y)
    for (int x = left; x <= right; ++x)
      if (inside(x + 0.5f, y + 0.5f)) set(x, y);
}

void Frame::line(float x0, float y0, float x1, float y1, float thicknessPx) {
  const float dx = x1 - x0, dy = y1 - y0, lengthSq = std::max(dx * dx + dy * dy, 1e-6f), r = thicknessPx / 2;
  fill(std::min(x0, x1) - r, std::min(y0, y1) - r, std::max(x0, x1) + r, std::max(y0, y1) + r, [=](float x, float y) {
    const float t = std::clamp(((x - x0) * dx + (y - y0) * dy) / lengthSq, 0.0f, 1.0f);
    const float ex = x - x0 - t * dx, ey = y - y0 - t * dy;
    return ex * ex + ey * ey <= r * r;
  });
}

void Frame::fillEye(const EyeShape& eye, bool innerIsRight, float shiftXPx, float shiftYPx, float pupilXPx, float pupilYPx) {
  const float cx = eye.centerXPx + shiftXPx, cy = eye.centerYPx + shiftYPx;
  const float halfW = eye.widthPx / 2, halfH = eye.heightPx / 2;
  fill(cx - halfW, cy - halfH, cx + halfW, cy + halfH, [&](float x, float y) {
    const float ax = x - cx, ay = y - cy;
    const float dx = std::max(std::fabs(ax) - (halfW - eye.radiusPx), 0.0f);
    const float dy = std::max(std::fabs(ay) - (halfH - eye.radiusPx), 0.0f);
    if (dx * dx + dy * dy > eye.radiusPx * eye.radiusPx) return false;
    const float inner = ax / halfW * (innerIsRight ? 1 : -1);  // +1 zur Nase
    if (ay < -halfH + eye.heightPx * (eye.lidTop + eye.lidTopSlope * inner * 0.5f)) return false;
    const float across = ax / halfW;
    if (ay > halfH - eye.heightPx * (eye.lidBottom + eye.lidBottomCurve * 0.5f * (1 - across * across) - eye.lidBottomCurve * 0.25f)) return false;
    if (eye.pupilPx >= 1) {
      const float px = ax - pupilXPx, py = ay - pupilYPx;
      if (px * px + py * py < eye.pupilPx * eye.pupilPx) return false;
    }
    return true;
  });
}

void Frame::draw(const Picture& p) {
  clear();
  if (!replacesEyes(p.symbol)) {
    fillEye(p.left, true, p.shiftXPx, p.shiftYPx, p.gazeXPx * 0.6f, p.gazeYPx * 0.6f);
    fillEye(p.right, false, p.shiftXPx, p.shiftYPx, p.gazeXPx * 0.6f, p.gazeYPx * 0.6f);
  }
  if (p.symbol != Symbol::None) drawSymbol(p);
}

void Frame::drawSymbol(const Picture& p) {
  const float cx = kWidthPx / 2 + p.shiftXPx, cy = p.centerYPx + p.shiftYPx;
  const float gx = cx + p.gazeXPx, gy = cy + std::clamp(p.gazeYPx * 0.6f, -3.5f, 3.5f);
  const float open = std::max(p.open, 0.06f);
  const float seconds = (p.timeMs % 60000) * 0.001f;
  switch (p.symbol) {
    case Symbol::Heart: {
      const float beat = 1 + 0.1f * std::pow(std::max(0.0f, std::sin(2 * kPi * 1.3f * seconds)), 4.0f);
      for (float side : {-1.0f, 1.0f}) {
        const float hx = gx + side * kEyeOffsetXPx, size = 16 * beat;
        fill(hx - 22, gy - 22, hx + 22, gy + 22, [=](float x, float y) {
          const float u = (x - hx) / size, v = -(y - gy - 2) / (size * open);
          const float a = u * u + v * v - 1;
          return a * a * a - u * u * v * v * v <= 0;
        });
      }
      break;
    }
    case Symbol::Spiral:
      for (float side : {-1.0f, 1.0f}) {
        const float sx = gx + side * (kEyeOffsetXPx + 2), turn = side * 2 * kPi * 0.7f * seconds;
        fill(sx - 22, gy - 22, sx + 22, gy + 22, [=](float x, float y) {
          const float dx = x - sx, dy = (y - gy) / open, r = std::sqrt(dx * dx + dy * dy);
          if (r > 21) return false;
          const float phase = r / 9.0f - (std::atan2(dy, dx) * side + turn * side) / (2 * kPi);
          return phase - std::floor(phase) < 0.5f;
        });
      }
      break;
    case Symbol::Cross:
      for (float side : {-1.0f, 1.0f}) {
        const float x = cx + side * kEyeOffsetXPx, h = 14 * open;
        line(x - 14, cy - h, x + 14, cy + h, 7);
        line(x - 14, cy + h, x + 14, cy - h, 7);
      }
      break;
    case Symbol::Visor: {
      const float glint = std::fmod(seconds, 3.0f) * 110 - 40;  // Lichtreflex wandert alle 3 s durch
      fill(gx - 56, gy - 14, gx + 56, gy + 16, [=](float x, float y) {
        const float ax = std::fabs(x - gx), ay = (y - gy) / open;
        const bool glasses = (ax < 54 && ay > -12 && ay < -6) || (ax > 6 && ax < 50 - std::max(0.0f, ay) * 0.4f && ax > 6 + std::max(0.0f, ay) * 0.5f && ay >= -6 && ay < 14);
        const float along = x - gx + 56 + ay * 0.7f - glint;
        return glasses && !(ay > -4 && ay < 12 && along > 0 && along < 5);
      });
      break;
    }
    case Symbol::Loading:
      for (int i = 0; i < 8; ++i) {
        const float a = 2 * kPi * i / 8, behind = std::fmod(seconds * 8 - i + 8000, 8.0f);
        const float r = std::max(1.2f, 5.5f - behind * 0.7f) * open, x = cx + 20 * std::cos(a), y = cy + 20 * std::sin(a);
        line(x, y, x, y, 2 * r);
      }
      break;
    case Symbol::Battery: {
      const bool lit = std::fmod(seconds, 1.0f) < 0.6f;
      fill(cx - 34, cy - 16, cx + 40, cy + 16, [=](float x, float y) {
        const float ax = std::fabs(x - cx), ay = std::fabs(y - cy) / open;
        if (ay < 6 && x > cx + 32 && x < cx + 38) return true;  // Pluspol
        if (ax > 32 || ay > 16) return false;
        return ax > 29 || ay > 13 || (lit && x < cx - 18 && ax < 26 && ay < 10);
      });
      break;
    }
    case Symbol::Search: {
      const int waves = 1 + static_cast<int>(seconds * 2.5f) % 3;
      const float y0 = cy + 18;
      line(cx, y0, cx, y0, 8 * open);
      fill(cx - 40, cy - 28, cx + 40, y0, [=](float x, float y) {
        const float dx = x - cx, dy = (y0 - y) / open, r = std::sqrt(dx * dx + dy * dy);
        if (dy < std::fabs(dx) * 0.8f) return false;
        for (int w = 1; w <= waves; ++w)
          if (std::fabs(r - w * 13) < 2.5f) return true;
        return false;
      });
      break;
    }
    case Symbol::None: break;
  }
}

ColumnRange Frame::changedColumns(const Frame& shown, int page) const {
  const auto& a = pages_[page];
  const auto& b = shown.pages_[page];
  int first = 0, last = kWidthPx - 1;
  while (first < kWidthPx && a[first] == b[first]) ++first;
  while (last >= first && a[last] == b[last]) --last;
  return {first, last};
}

}  // namespace eyes
