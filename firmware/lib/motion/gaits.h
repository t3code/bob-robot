// Die Gangarten aus dem Bewegungsstudio. Tabelle in gaits_data.cpp, erzeugt mit tools/gen_gaits.py.
#pragma once
#include <cstring>

#include "character.h"
#include "walker.h"

namespace motion {

struct Gait {
  const char* id;
  const char* title;
  WalkParams params;
};
constexpr int kGaitCount = 4;
extern const std::array<Gait, kGaitCount> kGaits;
extern const std::array<const char*, kMoodCount> kMoodTitles;

inline int gaitIndex(const char* id) {  // -1: unbekannt
  for (int i = 0; i < kGaitCount; ++i)
    if (!std::strcmp(kGaits[i].id, id)) return i;
  return -1;
}

}  // namespace motion
