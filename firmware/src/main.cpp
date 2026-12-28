// Startet alle Tasks. Nach dem Start sind alle Servos stromlos.
#include <Arduino.h>
#include <esp_system.h>

#include "board.h"
#include "cockpit.h"
#include "console.h"
#include "display.h"
#include "i2c_task.h"
#include "motion_task.h"
#include "net_task.h"
#include "storage.h"

#ifndef BOARD_REV
#error "BOARD_REV fehlt, bitte bob_v10 oder bob_v11 bauen"
#endif

void setup() {
  Serial.setRxBufferSize(2048);
  Serial.begin(115200);
  const bool brownout = esp_reset_reason() == ESP_RST_BROWNOUT;
  if (brownout) Serial.println("ACHTUNG: Spannungseinbruch, Akku oder Regler schwach");
  motion_task::begin(storage::loadCalibration(), storage::loadPose());
  motion_task::Command level;
  level.type = motion_task::CommandType::SetLevel;
  level.up = storage::loadLevel();
  motion_task::send(level);
  motion_task::Command style;
  style.type = motion_task::CommandType::SetStyle;
  style.style = storage::loadStyle();
  motion_task::send(style);
  const auto& p = board::kPins;
  const bool panelOk = ui::displayPanelBegin({p.lcdCs, p.lcdClk, p.lcdD0, p.lcdD1, p.lcdD2, p.lcdD3, p.lcdReset,
                                              board::kLcdWidthPx, board::kLcdHeightPx, board::kLcdColumnOffsetPx});
  i2c_task::begin();
  if (brownout) i2c_task::flashExpression(eyes::Expression::BatteryLow, 8000);
  net_task::begin();
  if (panelOk) cockpit::begin(brownout);
}

void loop() {
  console::poll();
  vTaskDelay(pdMS_TO_TICKS(10));
}
