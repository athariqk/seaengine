#include "editor_components.h"

#include "plugins/gui_plugin.h"

namespace sea::editor {

void register_editor_component_types( nc::Scene& scene )
{
    auto& world = scene.get_ecs();

    auto reg = [&world]( const nc::types::TypeInfo* type ) {
        if (type)
            world.register_component_type( type );
    };

    reg( nc::TypeDB::get()->find<EditorPlugin>() );
    reg( nc::TypeDB::get()->find<SelectedTag>() );
    reg( nc::TypeDB::get()->find<EditorGuiComponent>() );
}

bool is_internal_component( const nc::types::TypeInfo* type )
{
    if (!type)
        return true;
    if (type == nc::TypeDB::get()->find<nc::NodeRefComponent>() || type == nc::TypeDB::get()->find<SelectedTag>())
        return true;
    // editor-only components are not part of the authored scene.
    return type->name && std::strncmp( type->name, "sea::editor", 9 ) == 0;
}

} // namespace sea::editor
