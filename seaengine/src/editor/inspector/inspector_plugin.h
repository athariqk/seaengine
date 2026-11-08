#pragma once

#include <ncore/object/object_info.h>
#include <ncore/runtime/scene.h>
#include <ncore/types/variant.h>

namespace sea::editor {

class EditorFrame;
class PropertyGrid;

/**
 * @brief Feature-specific inspectors that extend the generic RTTI sheet.
 *
 * Hooks run per *record*, not just for the inspected value: a plugin is asked
 * about every record the grid expands, so a Ref<Material> nested inside a
 * component still gets the material section.
 *
 * Record hooks receive the grid so they can emit rows (begin_prop_row /
 * begin_tree_row) that participate in the current table, indentation and guides.
 * Content drawn directly with ImGui inside a table cell would be clipped to that
 * column, so use the grid helpers for anything involving a label/value pair.
 */
class InspectorPlugin : public nc::RefCounted {
    NCLASS( InspectorPlugin, nc::RefCounted )

public:
    virtual ~InspectorPlugin() = default;

    virtual bool can_handle( nc::TypedPtr p_value ) const = 0;

    /**
     * @brief Section that precedes the record's own fields.
     */
    virtual void parse_begin( nc::Scene& p_scene, PropertyGrid& grid, nc::TypedPtr p_value, int depth )
    {
        ( void ) p_scene;
        ( void ) grid;
        ( void ) p_value;
        ( void ) depth;
    }

    /**
     * @brief Per-field hook.
     *
     * Return true only if the field was fully drawn, including its row (call
     * grid.begin_prop_row yourself). Returning false hands the field to the
     * generic path, which draws the row itself.
     */
    virtual bool parse_property(
        nc::Scene& p_scene, PropertyGrid& grid, nc::TypedPtr p_value, const nc::types::FieldInfo& field,
        const char* label, int depth
    )
    {
        ( void ) p_scene;
        ( void ) grid;
        ( void ) p_value;
        ( void ) field;
        ( void ) label;
        ( void ) depth;
        return false;
    }

    /**
     * @brief Section that follows the record's own fields.
     */
    virtual void parse_end( nc::Scene& p_scene, PropertyGrid& grid, nc::TypedPtr p_value, int depth )
    {
        ( void ) p_scene;
        ( void ) grid;
        ( void ) p_value;
        ( void ) depth;
    }
};

} // namespace sea::editor
