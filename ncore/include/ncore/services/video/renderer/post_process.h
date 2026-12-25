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
 * @brief One fullscreen post-process effect.
 *
 * `material` must be a RenderType::POST material (SV_VertexID triangle, no VB).
 * `output` is the color RT this pass writes. RID 0 means write to the final target.
 */
struct PostEffectDesc {
    RID material;
    RID output; // 0 → final target
};

/**
 * @brief Describes a post-process chain run after render_view().
 */
struct PostProcessDesc {
    RID scene_color;              // Required. HDR or LDR color from the scene view.
    RID scene_depth;              // Optional.
    RID final_target;             // 0 = primary swapchain.
    Vec2i size;                   // Target dimensions. Must be > 0.
    Span<const PostEffectDesc> effects;
    StringView color_param = "Color";
    StringView depth_param = "Depth";
};

} // namespace nc
