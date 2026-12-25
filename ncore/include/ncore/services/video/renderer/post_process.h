// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: post_process.h

#pragma once

#include <ncore/foundation/collection.h>
#include <ncore/structs/rid.h>
#include <ncore/structs/vector.h>

namespace nc {

/**
 * @brief One fullscreen post-process effect owned by PostProcessRenderer.
 *
 * `material` must be a RenderType::POST material (SV_VertexID triangle, no VB).
 * `output` is the color RT this pass writes. RID 0 means write to the final target.
 *
 * The material RID itself is owned by RenderStorage; the renderer owns only the
 * ordered list of these descriptors.
 */
struct PostEffectDesc {
    RID material;
    RID output; // 0 → final target
};

/**
 * @brief Per-frame inputs for a post-process pass.
 *
 * The effect chain is owned by PostProcessRenderer and is not part of this desc.
 */
struct PostProcessDesc {
    RID scene_color;              // Required. HDR or LDR color from the scene view.
    RID scene_depth;              // Optional.
    RID final_target;             // 0 = primary swapchain.
    Vec2i size;                   // Target dimensions. Must be > 0.
    StringView color_param = "Color";
    StringView depth_param = "Depth";
};

} // namespace nc
