#include "gestures.h"

#include <algorithm>
#include <cstring>

namespace brain {
namespace {

motion::Pose keyPose(const GestureKey& key) {
  motion::Pose p;
  for (int i = 0; i < motion::kLegCount; ++i) p[i] = {key.angleCentiDeg[2 * i] * 0.01f, key.angleCentiDeg[2 * i + 1] * 0.01f};
  return p;
}

int keyIndexAt(const Gesture& gesture, float tS) {
  int i = 0;
  while (i < gesture.keyCount - 1 && tS * 1000 >= gesture.keys[i].endMs) ++i;
  return i;
}

}  // namespace

int gestureIndex(const char* id) {
  for (int i = 0; id && i < kGestureCount; ++i)
    if (!strcmp(id, kGestures[i].id)) return i;
  return -1;
}

float gestureDurationS(const Gesture& gesture) { return gesture.keys[gesture.keyCount - 1].endMs * 0.001f; }

const GestureKey& gestureKeyAt(const Gesture& gesture, float tS) { return gesture.keys[keyIndexAt(gesture, tS)]; }

motion::Pose gesturePose(const Gesture& gesture, float tS) {
  const int i = keyIndexAt(gesture, tS);
  const GestureKey& key = gesture.keys[i];
  const float startS = i ? gesture.keys[i - 1].endMs * 0.001f : 0;
  const motion::Pose from = i ? keyPose(gesture.keys[i - 1]) : motion::bodyPose({});
  float u = std::clamp((tS - startS) / (key.endMs * 0.001f - startS), 0.0f, 1.0f);
  if (!key.linear) u = u * u * (3 - 2 * u);
  return motion::blend(from, keyPose(key), u);  // blend() begrenzt
}

}  // namespace brain
