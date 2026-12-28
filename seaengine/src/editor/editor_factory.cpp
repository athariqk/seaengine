#include "editor_factory.h"

#include <ncore/app_context.h>
#include <ncore/runtime/scene.h>
#include <ncore/services/render_device.h>
#include <ncore/structs/quaternion.h>
#include <ncore/structs/rect.h>
#include <ncore/structs/vector.h>

#include "editor.h"
#include "inspector/drawers/color_drawer.h"
#include "inspector/drawers/math_drawer.h"
#include "inspector/drawers/resource_drawer.h"
#include "inspector/plugins/material_inspector.h"
#include "inspector/plugins/mesh_inspector.h"

#include <editor/panels/assets_panel.h>
#include <editor/panels/console_panel.h>
#include <editor/panels/inspector_panel.h>
#include <editor/panels/performance_panel.h>
#include <editor/panels/scene_tree_panel.h>
#include <editor/panels/toolbar_panel.h>

namespace sea::editor {

namespace {

void register_default_panels( Editor& editor )
{
    auto& scene = editor.get_scene();

    editor.register_drawer( nc::TypeDB::get()->find<nc::Vec3f>(), draw_vec3f_property );
    // editor.register_drawer( nc::TypeDB::get()->find<nc::Vec3i>(), draw_vec3i_property );
    editor.register_drawer( nc::TypeDB::get()->find<nc::Quaternion>(), draw_quaternion_property );
    editor.register_drawer( nc::TypeDB::get()->find<nc::Rect2f>(), draw_rect2f_property );
    editor.register_drawer( nc::TypeDB::get()->find<nc::Rect2i>(), draw_rect2i_property );
    editor.register_drawer( nc::TypeDB::get()->find<nc::Mat3f>(), draw_matrix3f_property );
    editor.register_drawer( nc::TypeDB::get()->find<nc::Mat4f>(), draw_matrix4f_property );
    editor.register_drawer( nc::TypeDB::get()->find<nc::Color>(), draw_color_property );
    editor.register_drawer( nc::TypeDB::get()->find<nc::RID>(), draw_rid_property );

    editor.register_panel( nc::Ref<ToolbarPanel>::create( scene, editor.get_settings() ) );
    editor.register_panel( nc::Ref<SceneTreePanel>::create( editor.get_selection() ) );
    auto inspector_panel = nc::Ref<InspectorPanel>::create( editor.get_selection(), editor.get_property_drawers() );
    inspector_panel->add_plugin( nc::Ref<MaterialInspectorPlugin>::create() );
    inspector_panel->add_plugin( nc::Ref<MeshInspectorPlugin>::create() );
    editor.register_panel( std::move( inspector_panel ) );
    editor.register_panel( nc::Ref<ResourceBrowserPanel>::create( editor.get_asset_pipeline() ) );
    editor.register_panel( nc::Ref<ConsolePanel>::create( editor.get_logs(), true ) );
    editor.register_panel( nc::Ref<PerformancePanel>::create( editor, true ) );
}

} // namespace

nc::Ptr<Editor> create_editor( nc::Scene& p_scene )
{
    auto* app = p_scene.get_app_ctx();
    if (!app)
        return nullptr;

    auto* render_device = app->services.resolve<nc::RenderDevice>();
    if (!render_device)
        return nullptr;

    auto editor = std::make_unique<Editor>( p_scene );
    editor->get_settings().load( Editor::DEFAULT_SETTINGS_PATH );

    register_default_panels( *editor );

    editor->apply_settings();
    editor->sort_panels();
    return editor;
}

} // namespace sea::editor
