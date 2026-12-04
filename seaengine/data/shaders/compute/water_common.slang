static const uint MAX_MAP_SIZE = 512; // must match WaveGenerator map_size
static const uint NUM_SPECTRA = 4;

struct CascadeIndex {
    uint cascade_index;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

struct SpectrumCompute {
    int seed_x;
    int seed_y;
    float tile_length_x;
    float tile_length_y;
    float alpha;
    float peak_frequency;
    float wind_speed;
    float angle_rad;
    float depth;
    float swell;
    float detail;
    float spread;
    uint cascade_index;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

struct SpectrumModulate {
    float tile_length_x;
    float tile_length_y;
    float depth;
    float time;
    uint cascade_index;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

struct FftUnpack {
    uint cascade_index;
    float whitecap;
    float foam_grow_rate;
    float foam_decay_rate;
    uint reset_foam;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};
