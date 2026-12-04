#include "scene_tree_panel.h"

#include <algorithm>
#include <filesystem>

#include <ncore/runtime/components.h>
#include <ncore/runtime/node.h>
#include <ncore/runtime/scene.h>
#include <ncore/utils/assert.h>

#include <editor/editor_components.h>

namespace sea::editor {

SceneTreePanel::SceneTreePanel( EditorSelection& p_selection ) :
    EditorPanel( "Scene Tree", DockSlot::LEFT_UPPER ),
    selection( p_selection )
{}

void SceneTreePanel::draw_contents( nc::Scene& p_scene )
{
    // draw_node stacks child slices on this arena. Start each frame empty.
    sorted_children.reset();

    nc::Node* root = p_scene.root();

    if (root) {
        ImGui::SetNextItemOpen( true, ImGuiCond_FirstUseEver );
        draw_node( *root, p_scene );
    }

    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload( "SCENE_TREE_NODE" )) {
            const nc::EcsEntity dragged_id = *static_cast<const nc::EcsEntity*>( payload->Data );
            nc::Node* dragged              = p_scene.get_node_from_entity( dragged_id );
            if (dragged && root && dragged != root)
                dragged->reparent_to( root );
        }
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload( "ASSET_PATH" )) {
        }
        ImGui::EndDragDropTarget();
    }

    if (ImGui::BeginPopupContextWindow( "Scene Tree Context Menu", ImGuiPopupFlags_NoOpenOverItems )) {
        if (ImGui::Button( "Spawn Child" ) && root) {
            const nc::EcsEntity root_id = root->get_id();
            p_scene.queue_task( [&p_scene, root_id]() {
                if (auto* root_node = p_scene.get_node_from_entity( root_id ))
                    root_node->create_child();
            } );
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void SceneTreePanel::post_end( nc::Scene& p_scene )
{
    draw_rename_modal( p_scene );
}

void SceneTreePanel::queue_destroy_subtree( nc::Node& node )
{
    for (auto& child : node.get_children())
        queue_destroy_subtree( child );
    node.destroy();
}

void SceneTreePanel::draw_node( nc::Node& node, nc::Scene& p_scene )
{
    const bool is_root = node.has_component<nc::RootNodeTag>();

    ImGui::PushID( static_cast<int>( node.get_id() ) );

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                               ImGuiTreeNodeFlags_DrawLinesFull | ImGuiTreeNodeFlags_DefaultOpen;
    if (node.get_child_count() == 0)
        flags |= ImGuiTreeNodeFlags_Leaf;
    if (node.get_id() == selection.get_selected_eid())
        flags |= ImGuiTreeNodeFlags_Selected;

    const auto name = node.get_name();
    const bool open = ImGui::TreeNodeEx( reinterpret_cast<void*>( node.get_id() ), flags, "%s", name.data() );

    // EditorSelection and the context menu must be resolved right after the item;
    // drag-drop below submits other widgets and would steal "last item".
    if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
        selection.select( node.get_id() );

    if (!is_root)
        ImGui::OpenPopupOnItemClick( "##node_menu", ImGuiPopupFlags_MouseButtonRight );

    if (!is_root && ImGui::BeginPopup( "##node_menu" )) {
        if (ImGui::MenuItem( "Spawn Child" )) {
            const nc::EcsEntity parent = node.get_id();
            p_scene.queue_task( [&p_scene, parent]() {
                if (auto* parent_node = p_scene.get_node_from_entity( parent ))
                    parent_node->create_child();
            } );
            ImGui::CloseCurrentPopup();
        }

        if (ImGui::MenuItem( "Rename" )) {
            const auto current = node.get_name();
            const auto len     = std::min( current.size(), sizeof( rename_buf ) - 1 );
            std::memcpy( rename_buf, current.data(), len );
            rename_buf[len] = '\0';
            rename_entity   = node.get_id();
            show_rename     = true;
            ImGui::CloseCurrentPopup();
        }

        ImGui::Separator();

        if (ImGui::MenuItem( "Delete" )) {
            nc::Node* selected = selection.node();
            if (selected && ( selected == &node || selected->is_descendant_of( node ) ))
                selection.clear();

            queue_destroy_subtree( node );
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    if (!is_root && ImGui::BeginDragDropSource( ImGuiDragDropFlags_None )) {
        // Entity ID, not Node*: pooled node pointers are recycled across frames.
        const nc::EcsEntity dragged_id = node.get_id();
        ImGui::SetDragDropPayload( "SCENE_TREE_NODE", &dragged_id, sizeof( dragged_id ) );
        ImGui::Text( "%s", name.data() );
        ImGui::EndDragDropSource();
    }

    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload( "SCENE_TREE_NODE" )) {
            const nc::EcsEntity dragged_id = *static_cast<const nc::EcsEntity*>( payload->Data );
            nc::Node* dragged              = node.get_scene()->get_node_from_entity( dragged_id );
            if (dragged && dragged != &node)
                dragged->reparent_to( &node );
        }
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload( "ASSET_PATH" )) {
        }
        ImGui::EndDragDropTarget();
    }

    if (open) {
        // Child queries follow archetype tables, so a component add (selection
        // tag, inspector) reshuffles iteration order. Entity ids are assigned at
        // creation and do not change; sort on them so the hierarchy stays put.
        //
        // One arena backs the whole walk. Append a slice and rewind it. reset()
        // would overwrite the caller's siblings mid-loop: expanding Root3D drops
        // Root2D and redraws a Root3D child (Skybox) in that slot.
        const size_t slice_begin = sorted_children.head();
        for (auto& child : node.get_children()) {
            nc::Node** slot = sorted_children.emplace( &child );
            NC_ASSERT_MSG( slot, "Scene tree child buffer exhausted" );
        }
        const size_t slice_end = sorted_children.head();

        std::sort(
            sorted_children.begin() + slice_begin, sorted_children.begin() + slice_end,
            []( const nc::Node* a, const nc::Node* b ) { return a->get_id() < b->get_id(); }
        );

        for (size_t index = slice_begin; index < slice_end; ++index)
            draw_node( **sorted_children[index], p_scene );

        sorted_children.set_head( slice_begin );
        ImGui::TreePop();
    }

    ImGui::PopID();
}

void SceneTreePanel::draw_rename_modal( nc::Scene& p_scene )
{
    if (show_rename) {
        ImGui::OpenPopup( "Node Rename" );
        show_rename = false;
    }

    if (!ImGui::BeginPopupModal( "Node Rename", nullptr, ImGuiWindowFlags_AlwaysAutoResize ))
        return;

    ImGui::InputText(
        "##rename", rename_buf, sizeof( rename_buf ),
        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll
    );

    const bool confirmed = ImGui::Button( "OK" ) || ImGui::IsKeyPressed( ImGuiKey_Enter );
    if (confirmed && rename_buf[0]) {
        nc::Node* to_rename = p_scene.get_node_from_entity( rename_entity );
        if (to_rename)
            to_rename->set_name( rename_buf );

        rename_entity = nc::INVALID_ENTITY_ID;
        ImGui::CloseCurrentPopup();
    }

    ImGui::SameLine();
    if (ImGui::Button( "Cancel" )) {
        rename_entity = nc::INVALID_ENTITY_ID;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace sea::editor
