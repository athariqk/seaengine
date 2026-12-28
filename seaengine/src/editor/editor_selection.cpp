#include "editor_selection.h"

#include <ncore/runtime/components.h>

#include "components.h"
#include "editor_components.h"
#include "video_plugin.h"

namespace sea::editor {

//------------------------------------------------------------------------------
// EditorSelection
//------------------------------------------------------------------------------

namespace {

nc::EcsQuery selection_query( nc::EcsWorld& world )
{
    return world.query( "EditorSelection" ).with<SelectedTag>().build();
}

} // namespace

void EditorSelection::refresh( Editor& p_editor )
{
    auto& world    = scene.get_ecs();
    const auto old = selection;

    // Drop any cached entity selection and re-read the tag from the world.
    nc::EcsEntity found = nc::INVALID_ENTITY_ID;
    auto query          = selection_query( world );
    for (auto ctx : query.entities())
        found = ctx.entity();

    if (found != nc::INVALID_ENTITY_ID) {
        // The tag wins: an entity selection supersedes an asset selection.
        selection = found;
    } else if (std::holds_alternative<nc::EcsEntity>( selection )) {
        selection = nc::INVALID_ENTITY_ID;
    }

    if (selection != old)
        ++version;

    draw_gizmos( p_editor );
}

void EditorSelection::select_asset( nc::StringView p_path )
{
    selection = nc::String( p_path.data(), p_path.size() );
    ++version;
}

void EditorSelection::select( nc::EcsEntity entity )
{
    clear();

    if (entity != nc::INVALID_ENTITY_ID)
        scene.get_ecs().entity( entity ).add<SelectedTag>( SelectedTag{} ).build();

    selection = entity;
}

void EditorSelection::clear()
{
    previous_sel_entities.reset();

    auto& world = scene.get_ecs();

    auto query = selection_query( world );
    for (auto ctx : query.entities())
        previous_sel_entities.emplace( ctx.entity() );

    for (auto entity : previous_sel_entities)
        world.remove_component<SelectedTag>( entity );

    selection = nc::INVALID_ENTITY_ID;
    ++version;
}

nc::EcsEntity EditorSelection::get_selected_eid() const
{
    const nc::EcsEntity* entity = std::get_if<nc::EcsEntity>( &selection );
    return entity ? *entity : nc::INVALID_ENTITY_ID;
}

nc::Node* EditorSelection::node() const
{
    const nc::EcsEntity* entity = std::get_if<nc::EcsEntity>( &selection );
    if (!entity || *entity == nc::INVALID_ENTITY_ID)
        return nullptr;
    return scene.get_node_from_entity( *entity );
}

nc::StringView EditorSelection::get_selected_asset() const
{
    const nc::String* asset = std::get_if<nc::String>( &selection );
    return asset ? nc::StringView( *asset ) : nc::StringView{};
}

bool EditorSelection::is_asset() const
{
    return std::holds_alternative<nc::String>( selection );
}

/**
 * @brief Bumps whenever the selection changes.
 */
uint64_t EditorSelection::get_version() const
{
    return version;
}

void EditorSelection::draw_gizmos( Editor& p_editor )
{
    auto selected = node();
    if (!selected)
        return;

    auto& scene      = p_editor.get_scene();
    auto* rs         = scene.get_ecs().get_singleton_const_or_null<RenderState>();
    auto* compositor = rs ? rs->compositor : nullptr;
    if (!compositor)
        return;

    auto* xform = selected->get_component_or_null<nc::Transform3DComponent>();
    if (!xform)
        return;

    const ImGuiViewport* vp = ImGui::GetMainViewport();

    ImGuizmo::SetDrawlist( ImGui::GetBackgroundDrawList() );
    ImGuizmo::SetRect( vp->Pos.x, vp->Pos.y, vp->Size.x, vp->Size.y );

    // look for a camera.
    nc::EcsEntity found_cam;
    auto cam_query = scene.get_ecs().query( "ActiveCamera" ).with<nc::ActiveCameraTag, nc::CameraComponent>().build();
    for (auto ctx : cam_query.entities())
        found_cam = ctx.entity();
    auto cam_node = scene.get_node_from_entity( found_cam );
    if (!cam_node)
        return;

    auto cam = cam_node->get_component_const_or_null<nc::CameraComponent>();
    if (!cam)
        return;

    auto projection_mat = compositor->spatial().camera_get_perspective_proj( cam->source );
    auto view_mat       = compositor->spatial().camera_get_transform( cam->source ).affine_inverse();

    auto* parent            = selected->get_parent();
    auto* parent_xform      = parent ? parent->get_component_or_null<nc::Transform3DComponent>() : nullptr;
    nc::Mat4f parent_global = parent_xform ? parent_xform->global : nc::Mat4f::identity();
    nc::Mat4f contrib       = xform->parent_contrib( parent_global );

    nc::Mat4f world = xform->global;
    auto mode       = p_editor.get_settings().global_xform_gizmo ? ImGuizmo::WORLD : ImGuizmo::LOCAL;
    auto operation  = static_cast<ImGuizmo::OPERATION>( p_editor.get_settings().xform_gizmo_operation );

    if (ImGuizmo::Manipulate( view_mat.data(), projection_mat.data(), operation, mode, world.data() ))
        xform->from_matrix( contrib.affine_inverse() * world );
}

} // namespace sea::editor
