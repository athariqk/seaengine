// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: video_plugin.h

#pragma once

#include <ncore/runtime/ecs/ecs_component.h>

#include "renderer/compositor.h"

namespace nc {
class Scene;
}

NC_COMPONENT( RenderState )
{
    Compositor* compositor = nullptr;
};

/**
 * @brief Register the SeaEngine video/window/render ECS plugin on a scene.
 */
void register_video_plugin( nc::Scene& scene, Compositor* p_compositor );
void unregister_video_plugin( nc::Scene& scene );
