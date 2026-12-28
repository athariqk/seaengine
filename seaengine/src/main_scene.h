// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: main_scene.h

#pragma once

#include <ncore/runtime/resources/environment_map.h>
#include <ncore/runtime/resources/image.h>
#include <ncore/runtime/scene.h>

#include "renderer/compositor.h"

#include <water/wave_generator.h>

namespace nc {
class ResourceLoader;
}

class MainScene : public nc::Scene {
public:
    ~MainScene();

    void on_ready() override;
    void on_exit() override;

    nc::Node* get_root_3d() const;
    nc::Node* get_root_2d() const;

private:
    void create_environment();
    void create_water( nc::Node* p_camera );
    void create_reference_object();

private:
    bool editor_mode            = false;
    nc::Node* root_3d           = nullptr;
    nc::Node* root_2d           = nullptr;
    nc::ResourceLoader* _loader = nullptr;
    nc::RenderDevice* _rd       = nullptr;

    nc::Ptr<Compositor> _compositor;
    nc::Ref<nc::EnvironmentMap> environment_map;
    nc::Ref<nc::Texture2d> foam_texture;
    WaveGenerator wave_gen;
};
