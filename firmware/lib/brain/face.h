// Welches Gesicht passt zum Zustand? Verbindet Bewegung, Joystick und Gesten mit den Augen. Reines C++.
#pragma once
#include "brain.h"
#include "eyes.h"

namespace brain {

struct FaceInput {
  State state = State::Rest;
  float stateTimeS = 0;
  servo::Mode mode = servo::Mode::Off;
  Drive drive;
  int gesture = -1;  // Index in kGestures
  float gestureTimeS = 0;
  bool touching = false;  // Finger auf dem Display, Blick folgt
  float touchX = 0, touchY = 0;
  bool chosen = false;  // am Handy ausgesuchter Ausdruck
  eyes::Expression chosenExpression = eyes::Expression::Neutral;
  bool looking = false;  // Blick mit dem Finger am Handy
  float lookX = 0, lookY = 0;
  int mood = motion::kMoodOff;
  float moodLeft = 0, moodUp = 0;  // wohin BOB von selbst schaut
};

eyes::Face faceFor(const FaceInput& in);

}  // namespace brain
