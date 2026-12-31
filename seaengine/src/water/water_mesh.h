// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: water_mesh.h

#pragma once

#include <cstdint>

#include <ncore/object/reference.h>

namespace nc {
class Mesh;
} // namespace nc

struct WaterMeshDesc {
    uint32_t cells       = 64;        // quads per side per level (rounded up to a multiple of 4, min 4)
    uint32_t levels      = 0;         // 0 = auto: enough levels to reach `horizon`
    float base_spacing   = 3.5f;      // quad size of level 0
    float horizon        = 450000.0f; // half extent to reach when levels == 0
    float far_extent     = 1.0e6f;
    uint32_t chunk_cells = 0;         // vertex-generation block size in quads per level (0 = one block per level)
    uint32_t center_refinement = 1;   // extra half-spacing clipmap levels around the camera
};

/**
 * @brief Creates water clipmap mesh.
 */
nc::Ref<nc::Mesh> create_water_clipmap( WaterMeshDesc const& desc = {} );
