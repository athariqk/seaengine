#include "mesh_inspector.h"

#include <ncore/runtime/resources/mesh.h>

namespace sea::editor {

MeshInspectorPlugin::MeshInspectorPlugin() = default;

bool MeshInspectorPlugin::can_handle( nc::TypedPtr p_value ) const
{
    return p_value.try_as<nc::Mesh>();
}

void MeshInspectorPlugin::parse_begin( nc::Scene& p_scene, PropertyGrid& grid, nc::TypedPtr p_value, int p_depth ) {}

void MeshInspectorPlugin::parse_end( nc::Scene& p_scene, PropertyGrid& grid, nc::TypedPtr p_value, int p_depth ) {}

} // namespace sea::editor
