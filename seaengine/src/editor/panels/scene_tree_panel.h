#pragma once

#include <ncore/runtime/node.h>

#include "editor_panel.h"

namespace nc {
class Scene;
}

namespace sea::editor {

class EditorAssets;
class EditorSelection;

/**
 * @brief Scene hierarchy for node selection, reparenting, spawn/delete and rename.
 */
class SceneTreePanel final : public EditorPanel {
public:
    SceneTreePanel( EditorSelection& p_selection NC_LIFETIME_BOUND, EditorAssets& p_assets NC_LIFETIME_BOUND );

    void draw_contents( nc::Scene& p_scene ) override;

    void post_end( nc::Scene& p_scene ) override;

private:
    void queue_destroy_subtree( nc::Node& node );
    void draw_node( nc::Node& node, nc::Scene& p_scene );
    void draw_rename_modal( nc::Scene& p_scene );

    EditorSelection& selection;
    EditorAssets& assets;

    nc::EcsEntity rename_entity = nc::INVALID_ENTITY_ID;
    char rename_buf[256]        = {};
    bool show_rename            = false;
    nc::BumpAllocator<nc::Node*> sorted_children;
};

} // namespace sea::editor
