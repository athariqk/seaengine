#pragma once

#include <editor/inspector/inspector_plugin.h>

namespace sea::editor {

class EditorAssets;

/**
 * @brief Material component inspector for shader uniforms and textures.
 * Immediate feedback, sections, color pickers, drag-drop textures. Godot-inspired but
 * keeps our Ref + RTTI model.
 */
class MaterialInspectorPlugin final : public InspectorPlugin {
public:
    explicit MaterialInspectorPlugin( EditorAssets& p_assets NC_LIFETIME_BOUND );

    bool can_handle( nc::TypedPtr p_value ) const override;

    void parse_begin( nc::Scene& p_scene, PropertyGrid& grid, nc::TypedPtr p_value, int p_depth ) override;

    void parse_end( nc::Scene& p_scene, PropertyGrid& grid, nc::TypedPtr p_value, int p_depth ) override;

private:
    EditorAssets& assets;
};

} // namespace sea::editor
