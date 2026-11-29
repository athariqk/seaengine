#pragma once

namespace nc {
class Node;
} // namespace nc

namespace sea {

class MainScene;
class WaveGenerator;

WaveGenerator& get_wave_generator();
nc::Node* register_water_sim( MainScene* p_scene );

} // namespace sea
