#pragma once

#include <ncore/runtime/node.h>

#include "editor_panel.h"

namespace nc {
class Scene;
}

namespace sea::editor {

class EditorSelection;

/**
 * @brief Scene hierarchy for node selection, reparenting, spawn/delete and rename.
 */
class SceneTreePanel final : public EditorPanel {
public:
    SceneTreePanel( EditorSelection& p_selection NC_LIFETIME_BOUND );

    void draw_contents( nc::Scene& p_scene ) override;

    void post_end( nc::Scene& p_scene ) override;

private:
    void queue_destroy_subtree( nc::Node& node );
    void draw_node( nc::Node& node, nc::Scene& p_scene );
    void draw_rename_modal( nc::Scene& p_scene );

    EditorSelection& selection;

    nc::EcsEntity rename_entity = nc::INVALID_ENTITY_ID;
    char rename_buf[256]        = {};
    bool show_rename            = false;
    // Scratch stack for draw_node. Holds every visible node for the frame:
    // each open node appends a slice and rewinds it. reset() inside the walk
    // would drop ancestor siblings.
    nc::BumpAllocator<nc::Node*> sorted_children{ 4096 };
};

} // namespace sea::editor
