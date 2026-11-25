// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: inspector_panel.cpp

#include "inspector_panel.h"

#include <algorithm>
#include <cstring>

#include <ncore/runtime/components.h>
#include <ncore/runtime/io/resource.h>
#include <ncore/runtime/node.h>
#include <ncore/runtime/scene.h>

#include <editor/editor_components.h>
#include <editor/editor_selection.h>
#include <editor/fs/utils.h>
#include <editor/inspector/property_grid.h>

namespace sea::editor {

namespace {

bool icontains( const char* hay, const char* needle )
{
    if (!needle || !*needle)
        return true;
    const size_t n = std::strlen( needle );
    for (; *hay; ++hay) {
        size_t i = 0;
        while (i < n && hay[i] &&
               std::tolower( static_cast<unsigned char>( hay[i] ) ) ==
                   std::tolower( static_cast<unsigned char>( needle[i] ) ))
            ++i;
        if (i == n)
            return true;
    }
    return false;
}

void format_bytes( uint64_t b, char* out, size_t n )
{
    if (b < 1024)
        std::snprintf( out, n, "%llu B", static_cast<unsigned long long>( b ) );
    else if (b < 1024ull * 1024)
        std::snprintf( out, n, "%.1f KB", static_cast<double>( b ) / 1024.0 );
    else
        std::snprintf( out, n, "%.2f MB", static_cast<double>( b ) / ( 1024.0 * 1024.0 ) );
}

void draw_badge( const char* text, ImU32 color )
{
    const ImVec2 ts = ImGui::CalcTextSize( text );
    const ImVec2 pad( 7.0f, 2.0f );
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 end( p.x + ts.x + pad.x * 2.0f, p.y + ts.y + pad.y * 2.0f );
    ImDrawList* dl = ImGui::GetWindowDrawList();

    const ImU32 fill = ( color & 0x00FFFFFFu ) | ( 60u << 24 );
    dl->AddRectFilled( p, end, fill, 9.0f );
    dl->AddRect( p, end, color, 9.0f );
    dl->AddText( ImVec2( p.x + pad.x, p.y + pad.y ), color, text );
    ImGui::Dummy( ImVec2( end.x - p.x, end.y - p.y ) );
}

} // namespace

InspectorPanel::InspectorPanel( EditorSelection& p_selection, PropertyDrawerDB& p_drawers ) :
    EditorPanel( "Inspector", DockSlot::RIGHT_UPPER ), selection( p_selection ), property_drawers( p_drawers )
{}

void InspectorPanel::add_plugin( const nc::Ref<InspectorPlugin>& p_plugin )
{
    if (p_plugin)
        plugins.push_back( p_plugin );
}

void InspectorPanel::remove_plugin( const nc::Ref<InspectorPlugin>& p_plugin )
{
    const auto new_end =
        std::remove_if( plugins.begin(), plugins.end(), [p_plugin]( const nc::Ref<InspectorPlugin>& p ) {
            return p == p_plugin;
        } );
    plugins.erase( new_end, plugins.end() );
}

void InspectorPanel::draw_contents( nc::Scene& p_scene )
{
    if (selection.is_asset()) {
        draw_asset( p_scene, selection.get_selected_asset() );
        return;
    }

    nc::Node* selected = selection.node();
    if (!selected)
        ImGui::TextDisabled( "Nothing selected" );
    else
        draw_node( p_scene, *selected );
}

void InspectorPanel::draw_node( nc::Scene& p_scene, nc::Node& p_selected )
{
    auto& ecs = p_scene.get_ecs();

    draw_node_header( p_selected );
    ImGui::Spacing();
    draw_add_component( p_selected );
    ImGui::Spacing();

    const auto id = p_selected.get_id();

    for (auto& comp : p_selected.get_components()) {
        auto* type = ecs.resolve_component( comp.EcsId );
        if (!type || is_internal_component( type ))
            continue;

        void* data_ptr = p_selected.get_component_or_null( type );
        if (!data_ptr)
            continue;

        ImGui::PushID( reinterpret_cast<const void*>( static_cast<uintptr_t>( id ) ) );
        ImGui::PushID( reinterpret_cast<const void*>( static_cast<uintptr_t>( type->id.value ) ) );

        // ---- card header: title | [active] [...] ------------------------------
        char title[96];
        nc::types::prettify_type_name( type->name, title, sizeof title );

        ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 8.0f, 6.0f ) );
        const bool open =
            ImGui::CollapsingHeader( title, ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap );
        ImGui::PopStyleVar();
        ImGui::SetItemTooltip( "%s", type->name );
        ImGui::OpenPopupOnItemClick( "##compctx", ImGuiPopupFlags_MouseButtonRight );

        const ImVec2 hmin = ImGui::GetItemRectMin();
        const ImVec2 hmax = ImGui::GetItemRectMax();
        const float bh    = ImGui::GetFrameHeight();
        const float y     = hmin.y + ( ( hmax.y - hmin.y ) - bh ) * 0.5f;
        float x           = hmax.x - bh - 6.0f;

        ImGui::SetCursorScreenPos( ImVec2( x, y ) );
        if (ImGui::Button( "...##menu", ImVec2( bh, bh ) ))
            ImGui::OpenPopup( "##compctx" );

        x -= bh + 4.0f;
        ImGui::SetCursorScreenPos( ImVec2( x, y ) );
        ImGui::BeginDisabled( !comp.Toggleable );
        ImGui::Checkbox( "##active", &comp.Active );
        ImGui::EndDisabled();
        ImGui::SetItemTooltip( "Enabled" );

        ImGui::SetCursorScreenPos( ImVec2( hmin.x, hmax.y ) );
        ImGui::Dummy( ImVec2( 0.0f, 0.0f ) );

        nc::TypedPtr val( type, data_ptr );

        if (ImGui::BeginPopup( "##compctx" )) {
            if (ImGui::MenuItem( "Reset" )) {
                nc::TypedVar def = nc::TypedVar::default_of( type );
                if (def) {
                    type->replace( def.element_ptr( 0 ), data_ptr );
                    p_selected.notify_changed( type );
                }
            }
            if (ImGui::MenuItem( "Copy Values" ))
                clipboard.set( val );
            const bool can_paste =
                clipboard.has_value() && clipboard.get_type() && clipboard.get_type()->id == type->id;
            if (ImGui::MenuItem( "Paste Values", nullptr, false, can_paste )) {
                type->replace( clipboard.element_ptr( 0 ), data_ptr );
                p_selected.notify_changed( type );
            }
            ImGui::Separator();
            if (ImGui::MenuItem( "Remove Component" ))
                to_remove.emplace( type );
            ImGui::EndPopup();
        }

        if (open) {
            if (draw_body( p_scene, val ))
                p_selected.notify_changed( type );
            ImGui::Spacing();
        }

        ImGui::PopID();
        ImGui::PopID();
    }

    for (auto* type : to_remove)
        p_selected.remove_component( type );
    to_remove.reset();
}

void InspectorPanel::draw_node_header( nc::Node& p_node )
{
    const auto name = p_node.get_name();
    const auto id   = p_node.get_id();
    auto active     = p_node.get_active();

    ImGui::Checkbox( "##node_active", active );
    ImGui::SetItemTooltip( "Active" );
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted( name.data() );

    char idbuf[32];
    std::snprintf( idbuf, sizeof idbuf, "ID %llu", static_cast<unsigned long long>( id ) );
    ImGui::SameLine();
    const float w     = ImGui::CalcTextSize( idbuf ).x;
    const float avail = ImGui::GetContentRegionAvail().x;
    if (avail > w)
        ImGui::SetCursorPosX( ImGui::GetCursorPosX() + avail - w );
    ImGui::TextDisabled( "%s", idbuf );

    ImGui::Separator();
}

void InspectorPanel::draw_add_component( nc::Node& p_node )
{
    auto& ecs = p_node.get_scene()->get_ecs();

    if (ImGui::Button( "+  Add Component", ImVec2( -FLT_MIN, 0 ) ))
        ImGui::OpenPopup( "AddComponent" );

    const ImVec2 mn = ImGui::GetItemRectMin();
    const ImVec2 mx = ImGui::GetItemRectMax();
    ImGui::SetNextWindowPos( ImVec2( mn.x, mx.y + 2.0f ) );
    ImGui::SetNextWindowSizeConstraints( ImVec2( mx.x - mn.x, 0.0f ), ImVec2( mx.x - mn.x, 360.0f ) );

    if (!ImGui::BeginPopup( "AddComponent" ))
        return;

    if (ImGui::IsWindowAppearing()) {
        add_cursor = 0;
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth( -FLT_MIN );
    if (ImGui::InputTextWithHint( "##filter", "Search components...", component_filter, sizeof( component_filter ) ))
        add_cursor = 0;

    auto comp_types = ecs.get_component_types();
    const int count = static_cast<int>( comp_types.size() );
    bool moved      = false;
    if (ImGui::IsKeyPressed( ImGuiKey_DownArrow )) {
        ++add_cursor;
        moved = true;
    }
    if (ImGui::IsKeyPressed( ImGuiKey_UpArrow )) {
        --add_cursor;
        moved = true;
    }
    add_cursor = std::clamp( add_cursor, 0, std::max( 0, count - 1 ) );

    int pick = -1;
    if (count > 0 && ( ImGui::IsKeyPressed( ImGuiKey_Enter ) || ImGui::IsKeyPressed( ImGuiKey_KeypadEnter ) ))
        pick = add_cursor;

    if (ImGui::BeginChild( "##complist", ImVec2( 0, 220 ), ImGuiChildFlags_Borders )) {
        if (count == 0)
            ImGui::TextDisabled( "No matching components" );

        int i = 0;
        for (auto type : comp_types) {
            if (!type->is_record() || is_internal_component( type ) || p_node.has_component( type )) {
                i++;
                continue;
            }
            if (!icontains( type->name, component_filter )) {
                i++;
                continue;
            }

            char label[96];
            nc::types::prettify_type_name( type->name, label, sizeof label );
            ImGui::PushID( i );
            const bool sel = i == add_cursor;
            if (ImGui::Selectable( label, sel ))
                pick = i;
            if (ImGui::IsItemHovered() &&
                ( ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f ))
                add_cursor = i;
            if (sel && moved)
                ImGui::SetScrollHereY();
            ImGui::SetItemTooltip( "%s", type->name );
            ImGui::PopID();

            i++;
        }
    }
    ImGui::EndChild();

    if (pick >= 0) {
        p_node.add_component( comp_types[static_cast<size_t>( pick )] );
        component_filter[0] = '\0';
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void InspectorPanel::draw_asset( nc::Scene& p_scene, nc::StringView p_path ) {}

bool InspectorPanel::draw_body( nc::Scene& p_scene, nc::TypedPtr p_value )
{
    PropertyGrid grid( p_scene, &property_drawers, plugins );
    return grid.draw( p_value );
}

} // namespace sea::editor
