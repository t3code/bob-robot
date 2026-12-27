// Prüft die Pin-Tabellen beider Board-Versionen auf Doppelbelegung und verbotene Servo-Pins.
#include <unity.h>

#include "board.h"
#include "design_tokens.h"

void setUp() {}
void tearDown() {}

namespace {

void checkNoConflicts(const board::Pins& p) {
  const int8_t used[] = {p.lcdCs, p.lcdClk, p.lcdD0, p.lcdD1, p.lcdD2, p.lcdD3, p.lcdReset, p.lcdTe, p.i2cSda, p.i2cScl,
                         p.touchInt, p.imuInt1, p.imuInt2, p.sdCs, p.sdMosi, p.sdMiso, p.sdClk, p.batteryAdc, p.bootButton,
                         board::kDefaultServoPins[0], board::kDefaultServoPins[1], board::kDefaultServoPins[2],
                         board::kDefaultServoPins[3], board::kDefaultServoPins[4], board::kDefaultServoPins[5],
                         board::kDefaultServoPins[6], board::kDefaultServoPins[7]};
  bool seen[49] = {};
  for (int8_t pin : used) {
    if (pin == board::kNotConnected) continue;
    TEST_ASSERT_TRUE(pin >= 0 && pin <= 48);
    TEST_ASSERT_FALSE_MESSAGE(seen[pin], "Pin doppelt belegt");
    seen[pin] = true;
  }
}

void test_pins_v10() { checkNoConflicts(board::kPinsV10); }
void test_pins_v11() { checkNoConflicts(board::kPinsV11); }

void test_servo_pins_allowed() {
  const int8_t forbidden[] = {3, 45, 46, 9, 17, 18};
  for (int8_t pin : board::kDefaultServoPins)
    for (int8_t bad : forbidden) TEST_ASSERT_NOT_EQUAL(bad, pin);
}

void test_tokens_match_spec() {
  TEST_ASSERT_EQUAL_HEX32(0x73FFD9, tokens::kColorHudRgb);
  TEST_ASSERT_EQUAL_HEX32(0xFF3B30, tokens::kColorAlarmRgb);
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_pins_v10);
  RUN_TEST(test_pins_v11);
  RUN_TEST(test_servo_pins_allowed);
  RUN_TEST(test_tokens_match_spec);
  return UNITY_END();
}
