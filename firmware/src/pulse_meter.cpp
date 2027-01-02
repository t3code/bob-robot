#include "pulse_meter.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_timer.h>

#include <atomic>

namespace {

struct Channel {
  int8_t pin;
  volatile int64_t riseUs;  // 0: kein Impuls offen
  volatile uint32_t count, shortestUs, longestUs;
};

Channel channels[servo::kJointCount];
std::atomic<bool> active{false};

void IRAM_ATTR onEdge(void* argument) {
  auto& c = *static_cast<Channel*>(argument);
  const int64_t nowUs = esp_timer_get_time();
  if (gpio_get_level(static_cast<gpio_num_t>(c.pin))) {
    c.riseUs = nowUs;
    return;
  }
  if (!c.riseUs) return;
  const uint32_t widthUs = nowUs - c.riseUs;
  c.riseUs = 0;
  c.count = c.count + 1;
  if (widthUs < c.shortestUs) c.shortestUs = widthUs;
  if (widthUs > c.longestUs) c.longestUs = widthUs;
}

}  // namespace

namespace pulse_meter {

void start(const servo::Calibration& calibration) {
  if (active) return;
  for (int i = 0; i < servo::kJointCount; ++i) {
    auto& c = channels[i];
    c.pin = calibration.joints[i].pin;
    c.riseUs = 0;
    c.count = c.longestUs = 0;
    c.shortestUs = UINT32_MAX;
    gpio_isr_handler_add(static_cast<gpio_num_t>(c.pin), onEdge, &c);
  }
  active = true;
  Serial.println("Impulsmessung laeuft, 'pulses' zeigt das Ergebnis");
}

void arm() {
  if (!active) return;
  for (const auto& c : channels) {
    const auto pin = static_cast<gpio_num_t>(c.pin);
    gpio_input_enable(pin);
    gpio_set_intr_type(pin, GPIO_INTR_ANYEDGE);
    gpio_intr_enable(pin);
  }
}

void report() {
  active = false;
  for (int i = 0; i < servo::kJointCount; ++i) {
    const auto& c = channels[i];
    const auto pin = static_cast<gpio_num_t>(c.pin);
    gpio_intr_disable(pin);
    gpio_isr_handler_remove(pin);
    Serial.printf("%-8s IO%-2d %5lu Impulse, kuerzester %5lu us, laengster %5lu us\n", servo::kJointNames[i], c.pin,
                  static_cast<unsigned long>(c.count), static_cast<unsigned long>(c.count ? c.shortestUs : 0),
                  static_cast<unsigned long>(c.longestUs));
  }
}

}  // namespace pulse_meter
