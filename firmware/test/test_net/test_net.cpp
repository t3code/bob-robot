#include <unity.h>

#include "calibration.h"
#include "board.h"
#include "protocol.h"

using namespace net;

void setUp() {}
void tearDown() {}

namespace {

void test_drive_packet() {
  brain::Drive d;
  const uint8_t full[] = {1, 7, 127, 0x81, 0x80, 0, 255, 0};
  TEST_ASSERT_TRUE(parseDrive(full, 8, d));
  TEST_ASSERT_EQUAL_FLOAT(1, d.forward);
  TEST_ASSERT_EQUAL_FLOAT(-1, d.turnLeft);
  TEST_ASSERT_EQUAL_FLOAT(-1, d.roll);
  TEST_ASSERT_EQUAL_FLOAT(0, d.pitch);
  TEST_ASSERT_EQUAL_FLOAT(1, d.height);
  const uint8_t neutral[] = {1, 0, 0, 0, 0, 0, 128, 0};
  TEST_ASSERT_TRUE(parseDrive(neutral, 8, d));
  TEST_ASSERT_EQUAL_FLOAT(0, d.height);
  const uint8_t look[] = {kPacketDrive, 0, 0, 0, 127, 0, 128, kButtonYaw};  // rechter Stick nach rechts: Körper dreht nach rechts
  TEST_ASSERT_TRUE(parseDrive(look, 8, d));
  TEST_ASSERT_EQUAL_FLOAT(0, d.roll);
  TEST_ASSERT_EQUAL_FLOAT(-1, d.yaw);
  TEST_ASSERT_FALSE(parseDrive(neutral, 7, d));
  TEST_ASSERT_FALSE(parseDrive(neutral, 9, d));
  const uint8_t wrongType[] = {9, 0, 127, 0, 0, 0, 128, 0};
  TEST_ASSERT_FALSE(parseDrive(wrongType, 8, d));
}

void test_only_one_controls() {
  ControlOwner o;
  o.connected(11);
  o.connected(22);
  TEST_ASSERT_TRUE(o.mayControl(11));
  TEST_ASSERT_FALSE(o.mayControl(22));
  TEST_ASSERT_FALSE(o.mayControl(0));
  TEST_ASSERT_EQUAL(11, o.request(22));  // 11 muss gefragt werden
  TEST_ASSERT_FALSE(o.mayControl(22));
  TEST_ASSERT_FALSE(o.grant(22, 22));  // niemand nimmt sich die Steuerung selbst
  TEST_ASSERT_FALSE(o.grant(11, 99));
  TEST_ASSERT_TRUE(o.grant(11, 22));
  TEST_ASSERT_TRUE(o.mayControl(22));
  TEST_ASSERT_FALSE(o.mayControl(11));
}

void test_disconnect_frees_control() {
  ControlOwner o;
  o.connected(1);
  o.connected(2);
  o.disconnected(1);
  TEST_ASSERT_FALSE(o.mayControl(2));
  TEST_ASSERT_EQUAL(0, o.request(2));
  TEST_ASSERT_TRUE(o.mayControl(2));
  TEST_ASSERT_EQUAL(1, o.count());
  TEST_ASSERT_EQUAL(0, o.request(77));  // unbekannt
  TEST_ASSERT_TRUE(o.mayControl(2));
  for (uint32_t id = 3; id < 10; ++id) o.connected(id);
  TEST_ASSERT_EQUAL(kMaxClients, o.count());
}

void test_edit_calibration() {
  auto c = servo::defaultCalibration(board::kDefaultServoPins);
  std::string error;
  TEST_ASSERT_TRUE(servo::editCalibration(c, 0, "ok", 0, error));
  TEST_ASSERT_TRUE(c.joints[0].confirmed);
  TEST_ASSERT_TRUE(servo::editCalibration(c, 0, "trim", 2, error));
  TEST_ASSERT_FALSE(c.joints[0].confirmed);  // nach jeder Änderung neu bestätigen
  const auto before = c.toJson();
  TEST_ASSERT_FALSE(servo::editCalibration(c, 0, "pin", 46, error));
  TEST_ASSERT_FALSE(servo::editCalibration(c, 0, "pin", 2, error));
  TEST_ASSERT_FALSE(servo::editCalibration(c, 8, "trim", 0, error));
  TEST_ASSERT_FALSE(servo::editCalibration(c, 0, "quatsch", 0, error));
  TEST_ASSERT_EQUAL_STRING(before.c_str(), c.toJson().c_str());
}

}  // namespace

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_drive_packet);
  RUN_TEST(test_only_one_controls);
  RUN_TEST(test_disconnect_frees_control);
  RUN_TEST(test_edit_calibration);
  return UNITY_END();
}
