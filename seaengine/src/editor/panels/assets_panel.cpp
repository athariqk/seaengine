// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: assets_panel.cpp

#include "assets_panel.h"

#include <imgui.h>

#include "editor/io/resource_pipeline.h"

namespace sea::editor {

namespace {

/**
 * @brief Top-level directory of a source-root-relative key (empty for root files).
 */
nc::StringView top_level_directory( const nc::String& p_key )
{
    const size_t slash = p_key.find( '/' );
    if (slash == nc::String::npos)
        return {};

    return nc::StringView( p_key.data(), slash );
}

} // namespace

ResourceBrowserPanel::ResourceBrowserPanel( ResourcePipeline& p_pipeline ) :
    EditorPanel( "Data", DockSlot::LEFT_LOWER ),
    _pipeline( p_pipeline )
{}

void ResourceBrowserPanel::draw_contents( nc::Scene& )
{
    const ResourcePipeline::Status& status = _pipeline.get_status();

    bool enabled = _pipeline.is_enabled();
    if (ImGui::Checkbox( "Watch sources", &enabled ))
        _pipeline.set_enabled( enabled );

    ImGui::SameLine();
    ImGui::BeginDisabled( !enabled );
    if (ImGui::Button( "Recompile all" ))
        _pipeline.reload_all();
    ImGui::EndDisabled();

    if (!status.last_message.empty()) {
        const ImVec4 color = status.last_ok ? ImVec4( 0.55f, 0.85f, 0.55f, 1.0f ) : ImVec4( 1.0f, 0.45f, 0.40f, 1.0f );
        ImGui::TextColored( color, "%s", status.last_message.c_str() );
    }

    if (status.compiling) {
        ImGui::SameLine();
        ImGui::TextDisabled( "(compiling)" );
    }
    if (status.pending > 0) {
        ImGui::SameLine();
        ImGui::TextDisabled( "%d queued", status.pending );
    }

    const nc::StringView source_root = _pipeline.get_source_root();
    const nc::StringView output_root = _pipeline.get_output_root();
    ImGui::TextDisabled( "Source: %.*s", static_cast<int>( source_root.size() ), source_root.data() );
    ImGui::TextDisabled( "Output: %.*s", static_cast<int>( output_root.size() ), output_root.data() );

    ImGui::Separator();

    if (!enabled) {
        ImGui::TextDisabled( "Enable 'Watch sources' to recompile assets on save." );
        return;
    }

    ImGui::TextDisabled(
        "%zu sources   %d compiled   %d hot-reloaded", _pipeline.get_sources().size(), status.compiled, status.reloaded
    );

    ImGui::BeginChild( "##asset_list", ImVec2( 0, 0 ), ImGuiChildFlags_Borders );

    nc::StringView current_directory;
    for (const auto& key : _pipeline.get_sources()) {
        const nc::StringView directory = top_level_directory( key );
        if (directory != current_directory) {
            current_directory = directory;
            if (!directory.empty())
                ImGui::SeparatorText( directory.data() );
        }

        ImGui::PushID( key.c_str() );
        if (ImGui::Selectable( key.c_str() )) {
            // Click = recompile this one asset right now.
            _pipeline.compile( key );
        }

        const nc::StringView entry = _pipeline.get_entry( key );
        if (!entry.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled( "-> %.*s", static_cast<int>( entry.size() ), entry.data() );
        }
        ImGui::PopID();
    }

    ImGui::EndChild();
}

} // namespace sea::editor
