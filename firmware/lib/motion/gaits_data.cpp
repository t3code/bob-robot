// Erzeugt aus studio/gaits/*.json mit tools/gen_gaits.py. Nicht von Hand ändern.
#include "gaits.h"

namespace motion {

const std::array<Gait, kGaitCount> kGaits = {{
    {"elegant", "ELEGANT", {1.1053f, 0.2001f, 0.6956f, 0.0f, -0.1922f, 35.973f, 9.5902f, 0.5483f, 0.0f, 0.2963f, 4.6421f, -0.097f, 40.5327f, -0.023f, 0.1444f, 0.3701f, 0.0244f, 0.4039f, 0.9482f, 0.5982f, 0.3221f}},
    {"brisk", "ZÜGIG", {0.878f, 0.5338f, 0.6804f, 0.011f, -0.1841f, 39.3302f, 10.1863f, 0.5031f, 0.1199f, 0.6235f, 5.1158f, -0.0635f, 40.6784f, -0.1586f, 0.1633f, 0.2624f, 0.1059f, 0.3462f, 0.9454f, 0.6591f, 0.3325f}},
    {"quick", "FLOTT", {0.42f, 0.0705f, 0.5201f, 0.0176f, -0.0329f, 45.6889f, 5.6551f, 0.298f, 0.4566f, 0.0407f, 6.5211f, -0.1216f, 30.7478f, -0.1377f, 1.9226f, 0.2583f, 0.6528f, -0.2391f, 0.6495f, 0.5364f, 1.5982f}},
    {"sprint", "SPRINT", {0.34f, 0.081f, 0.5209f, 0.0f, -0.0194f, 44.0228f, 5.5912f, 0.3899f, 0.0f, 0.0081f, 8.2141f, 2.2468f, 30.3704f, -0.8966f, 0.8997f, 0.278f, 0.0477f, 0.1351f, 0.6746f, 0.6721f, 0.0f}},
}};

const std::array<const char*, kMoodCount> kMoodTitles = {{"AUS", "RUHIG", "NEUGIERIG", "FRÖHLICH", "SCHÜCHTERN"}};

}  // namespace motion
