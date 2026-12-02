#pragma once

#include <editor/inspector/inspector_plugin.h>

namespace sea::editor {

/**
 * @brief Material component inspector for shader uniforms and textures.
 */
class MaterialInspectorPlugin final : public InspectorPlugin {
public:
    explicit MaterialInspectorPlugin();

    bool can_handle( nc::TypedPtr p_value ) const override;
    void parse_begin( nc::Scene& p_scene, PropertyGrid& grid, nc::TypedPtr p_value, int p_depth ) override;
    void parse_end( nc::Scene& p_scene, PropertyGrid& grid, nc::TypedPtr p_value, int p_depth ) override;
};

} // namespace sea::editor
