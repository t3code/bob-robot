#include <unity.h>

#include <cmath>
#include <cstdio>

#include "eyes.h"

using namespace eyes;

void setUp() {}
void tearDown() {}

namespace {

int litPixels(const Frame& f) {
  int n = 0;
  for (int y = 0; y < kHeightPx; ++y)
    for (int x = 0; x < kWidthPx; ++x) n += f.pixel(x, y);
  return n;
}

Picture settle(Animator& a, const Face& face, uint32_t untilMs) {
  Picture p;
  for (uint32_t t = 0; t <= untilMs; t += 20) p = a.update(t, face);
  return p;
}

void test_neutral_eyes_symmetric() {
  Animator a;
  Frame f;
  Picture p = a.update(0, {});
  p.shiftXPx = p.shiftYPx = 0;
  f.draw(p);
  TEST_ASSERT_TRUE(f.pixel(39, 32));
  TEST_ASSERT_TRUE(f.pixel(88, 32));
  TEST_ASSERT_FALSE(f.pixel(64, 32));
  for (int y = 0; y < kHeightPx; ++y)
    for (int x = 0; x < kWidthPx; ++x) TEST_ASSERT_EQUAL(f.pixel(x, y), f.pixel(kWidthPx - 1 - x, y));
}

void test_stays_inside_and_blinks() {
  Animator a(42);
  int blinks = 0;
  bool closed = false;
  for (uint32_t t = 0; t < 60000; t += 20) {
    const Picture p = a.update(t, {Expression::Neutral, (t / 1000) % 2 ? 5.0f : -5.0f, (t / 700) % 2 ? NAN : -5.0f});
    TEST_ASSERT_TRUE(p.left.centerXPx - p.left.widthPx / 2 >= 2 && p.right.centerXPx + p.right.widthPx / 2 <= kWidthPx - 2);
    TEST_ASSERT_TRUE(p.left.centerYPx - p.left.heightPx / 2 >= 1.9f && p.left.centerYPx + p.left.heightPx / 2 <= kHeightPx - 1.9f);
    const bool nowClosed = p.left.heightPx < 12;
    if (nowClosed && !closed) ++blinks;
    closed = nowClosed;
  }
  TEST_ASSERT_TRUE(blinks >= 9 && blinks <= 30);  // 60 s, alle 2 bis 6 s
}

// Das Fenster im Gehäuse sitzt höher als die Mitte des OLED, die untersten zwei Zeilen sind verdeckt.
void test_raised_and_bottom_rows_free() {
  static Frame f;
  for (int raise : {0, kDefaultRaisePx, 99}) {
    for (int e = 0; e < kExpressionCount; ++e) {
      Animator a(7);
      a.setRaise(raise);
      for (uint32_t t = 0; t < 50000; t += 40) {
        const Picture p = a.update(t, {static_cast<Expression>(e), (t / 900) % 3 - 1.0f, (t / 2700) % 3 - 1.0f});
        f.draw(p);
        TEST_ASSERT_TRUE(p.left.centerYPx - p.left.heightPx / 2 >= 1.9f);
        for (int x = 0; x < kWidthPx; ++x) {
          TEST_ASSERT_FALSE_MESSAGE(f.pixel(x, 62) || f.pixel(x, 63), kExpressionNames[e]);
          if (raise == kDefaultRaisePx) TEST_ASSERT_FALSE_MESSAGE(f.pixel(x, 0), kExpressionNames[e]);
        }
      }
    }
  }
  Animator a;
  a.setRaise(5);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 27, a.update(0, {}).left.centerYPx);
}

// Jeder Ausdruck ist sichtbar und unterscheidet sich von allen anderen. Schreibt ein Übersichtsbild zum Ansehen.
void test_expressions_visible_and_distinct() {
  static Frame frames[kExpressionCount];
  for (int e = 0; e < kExpressionCount; ++e) {
    Animator a;
    Picture p = settle(a, {static_cast<Expression>(e), 0, 0}, 1000);
    frames[e].draw(p);
    TEST_ASSERT_GREATER_THAN_MESSAGE(100, litPixels(frames[e]), kExpressionNames[e]);
    for (int other = 0; other < e; ++other) {
      int different = 0;
      for (int y = 0; y < kHeightPx; ++y)
        for (int x = 0; x < kWidthPx; ++x) different += frames[e].pixel(x, y) != frames[other].pixel(x, y);
      TEST_ASSERT_GREATER_THAN_MESSAGE(150, different, kExpressionNames[e]);
    }
  }
  constexpr int kColumns = 6, kGap = 8;
  const int rows = (kExpressionCount + kColumns - 1) / kColumns;
  const int w = kColumns * (kWidthPx + kGap), h = rows * (kHeightPx + kGap);
  if (FILE* out = fopen("../.tmp/eyes.pgm", "wb")) {
    fprintf(out, "P5 %d %d 255\n", w, h);
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) {
        const int col = x / (kWidthPx + kGap), row = y / (kHeightPx + kGap), e = row * kColumns + col;
        const int px = x % (kWidthPx + kGap), py = y % (kHeightPx + kGap);
        const bool inside = px < kWidthPx && py < kHeightPx && e < kExpressionCount;
        fputc(inside ? (frames[e].pixel(px, py) ? 255 : 0) : 70, out);
      }
    fclose(out);
  }
}

void test_expression_changes_smoothly() {
  Animator a;
  settle(a, {Expression::Neutral, 0, 0}, 1000);
  float last = a.update(1020, {}).left.lidTop;
  for (uint32_t t = 1040; t < 1600; t += 20) {
    const float now = a.update(t, {Expression::Tired, 0, 0}).left.lidTop;
    TEST_ASSERT_TRUE(std::fabs(now - last) < 0.2f);
    last = now;
  }
  TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.55f, last);
  bool sawClosed = false;
  Picture p;
  for (uint32_t t = 1600; t < 2000; t += 20) {
    p = a.update(t, {Expression::Love, 0, 0});
    sawClosed |= p.left.heightPx < 12 || p.open < 0.25f;
  }
  TEST_ASSERT_TRUE(sawClosed && p.symbol == Symbol::Heart);
}

void test_names() {
  TEST_ASSERT_EQUAL(static_cast<int>(Expression::WinkLeft), expressionIndex("wink_left"));
  TEST_ASSERT_EQUAL(-1, expressionIndex("quatsch"));
  TEST_ASSERT_EQUAL(-1, expressionIndex(nullptr));
}

void test_changed_columns() {
  Frame a, b;
  TEST_ASSERT_TRUE(a.changedColumns(b, 0).empty());
  a.page(3)[10] = 1;
  a.page(3)[20] = 1;
  TEST_ASSERT_EQUAL(10, a.changedColumns(b, 3).first);
  TEST_ASSERT_EQUAL(20, a.changedColumns(b, 3).last);
  TEST_ASSERT_TRUE(a.changedColumns(b, 2).empty());
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_neutral_eyes_symmetric);
  RUN_TEST(test_stays_inside_and_blinks);
  RUN_TEST(test_raised_and_bottom_rows_free);
  RUN_TEST(test_expressions_visible_and_distinct);
  RUN_TEST(test_expression_changes_smoothly);
  RUN_TEST(test_names);
  RUN_TEST(test_changed_columns);
  return UNITY_END();
}
