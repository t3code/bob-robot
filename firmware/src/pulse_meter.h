// Misst die echten Impulse an den acht Servopins (Konsole: pulses). Nur zur Diagnose, sonst abgeschaltet.
#pragma once
#include "calibration.h"

namespace pulse_meter {

void start(const servo::Calibration& calibration);
void arm();     // jeden Takt aus dem Bewegungs-Task: An- und Abhängen der PWM schaltet den Eingang ab
void report();  // ausgeben und abschalten

}  // namespace pulse_meter
