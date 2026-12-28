// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: performance_panel.cpp

#include "performance_panel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include <imgui_internal.h>

#include <ncore/app_context.h>
#include <ncore/runtime/scene.h>
#include <ncore/services/render_device.h>
#include <ncore/services/servicedb.h>
#include <ncore/graphics/gfx_interface.h>
#include <ncore/structs/rid.h>
#include <ncore/structs/vector.h>

#include <editor/editor.h>
#include <video_plugin.h>

namespace sea::editor {

PerformancePanel::PerformancePanel( const Editor& p_editor, bool p_visible ) :
    EditorPanel( TITLE, DockSlot::FLOATING, 0, p_visible, false ),
    editor( p_editor )
{}

ImGuiWindowFlags PerformancePanel::window_flags() const
{
    return ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
           ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse |
           ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing |
           ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_AlwaysAutoResize;
}

void PerformancePanel::pre_begin( nc::Scene& )
{
    if (!get_visible())
        return;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImVec2 position(
        viewport->WorkPos.x + viewport->WorkSize.x - OVERLAY_MARGIN, viewport->WorkPos.y + FALLBACK_Y_OFFSET
    );

    if (ImGuiDockNode* central = ImGui::DockBuilderGetCentralNode( editor.get_dockspace_id() )) {
        position.x = central->Pos.x + central->Size.x - OVERLAY_MARGIN;
        position.y = central->Pos.y + OVERLAY_MARGIN;
    }

    ImGui::SetNextWindowPos( position, ImGuiCond_Always, ImVec2( 1.0f, 0.0f ) );
    ImGui::SetNextWindowBgAlpha( 0.65f );
}

void PerformancePanel::sample( double p_delta_time )
{
    const double dt      = std::max( p_delta_time, 0.0 );
    const float frame_ms = static_cast<float>( dt * 1000.0 );

    history[history_head] = frame_ms;
    history_head          = ( history_head + 1 ) % HISTORY_SIZE;
    history_count         = std::min( history_count + 1, HISTORY_SIZE );

    if (ema_ms <= 0.0) {
        ema_ms = frame_ms;
    } else {
        const double alpha = 1.0 - std::exp( -dt / SMOOTHING_SEC );
        ema_ms += ( frame_ms - ema_ms ) * alpha;
    }
}

void PerformancePanel::refresh_display( double p_delta_time )
{
    display_timer += p_delta_time;
    if (display_timer < DISPLAY_INTERVAL && display_fps > 0.0)
        return;

    display_timer = 0.0;
    display_ms    = p_delta_time * 1000.0;
    display_fps   = ema_ms > 0.0 ? 1000.0 / ema_ms : 0.0;

    if (history_count == 0) {
        display_avg_ms = 0.0;
        display_max_ms = 0.0;
        return;
    }

    double total = 0.0;
    double peak  = 0.0;
    for (int i = 0; i < history_count; ++i) {
        total += history[i];
        peak = std::max( peak, static_cast<double>( history[i] ) );
    }
    display_avg_ms = total / static_cast<double>( history_count );
    display_max_ms = peak;
}

const char* format_count( uint64_t p_value, char* p_buffer, size_t p_size )
{
    if (p_value >= 1'000'000)
        std::snprintf( p_buffer, p_size, "%.2f M", static_cast<double>( p_value ) / 1'000'000.0 );
    else if (p_value >= 1'000)
        std::snprintf( p_buffer, p_size, "%.1f k", static_cast<double>( p_value ) / 1'000.0 );
    else
        std::snprintf( p_buffer, p_size, "%llu", static_cast<unsigned long long>( p_value ) );
    return p_buffer;
}

void PerformancePanel::draw_contents( nc::Scene& p_scene )
{
    nc::AppContext* app = p_scene.get_app_ctx();
    if (app) {
        sample( app->delta_time );
        refresh_display( app->delta_time );
    }

    const ImVec4 fps_color = display_fps >= 55.0   ? ImVec4( 0.35f, 0.85f, 0.95f, 1.0f )
                             : display_fps >= 28.0 ? ImVec4( 0.95f, 0.85f, 0.35f, 1.0f )
                                                   : ImVec4( 1.00f, 0.45f, 0.40f, 1.0f );

    ImGui::TextColored( fps_color, "%.1f FPS", display_fps );
    ImGui::SameLine();
    ImGui::TextDisabled( "| %.2f ms", display_ms );

    if (history_count >= 2) {
        float ordered[HISTORY_SIZE] = {};
        const int oldest            = ( history_head - history_count + HISTORY_SIZE ) % HISTORY_SIZE;
        float graph_max             = MIN_GRAPH_MAX_MS;

        for (int i = 0; i < history_count; ++i) {
            ordered[i] = history[( oldest + i ) % HISTORY_SIZE];
            graph_max  = std::max( graph_max, ordered[i] * 1.1f );
        }

        ImGui::PlotLines(
            "##frame_time", ordered, history_count, 0, nullptr, 0.0f, graph_max, ImVec2( GRAPH_WIDTH, GRAPH_HEIGHT )
        );
    }

    ImGui::Text( "avg %.2f ms   max %.2f ms", display_avg_ms, display_max_ms );

    auto* rs         = p_scene.get_ecs().get_singleton_const_or_null<RenderState>();
    auto* compositor = rs ? rs->compositor : nullptr;
    auto* device     = app ? app->services.resolve<nc::RenderDevice>() : nullptr;
    if (!compositor || !device)
        return;

    ImGui::Separator();

    const nc::RenderStats stats = compositor->get_stats();

    if (nc::GfxInterface* gfx = device->get_graphics_api()) {
        const nc::GfxInterface::Stats gfx_stats = gfx->get_stats();

        ImGui::Text( "GPU frame    %.2f ms", gfx_stats.frame_gpu_ms );
        ImGui::TextDisabled( "  compute    %.2f ms", gfx_stats.compute_gpu_ms );
        ImGui::TextDisabled( "  graphics   %.2f ms", gfx_stats.gpu_duration_ms );

        char tri[32] = {};
        char vtx[32] = {};
        ImGui::Text(
            "Tris %s   Vtx %s", format_count( gfx_stats.input_primitives, tri, sizeof( tri ) ),
            format_count( gfx_stats.input_vertices, vtx, sizeof( vtx ) )
        );
    } else {
        ImGui::TextDisabled( "GPU stats unavailable" );
    }

    for (uint32_t i = 0; i < stats.pass_count && i < nc::RenderStats::MAX_PASS_TIMESTAMPS; ++i) {
        if (!stats.pass_name[i])
            continue;
        ImGui::TextDisabled( "  %s   %.2f ms", stats.pass_name[i], stats.pass_duration_ms[i] );
    }

    const bool vsync = compositor->get_settings().vsync;
    nc::Vec2i size   = {};
    if (const nc::RID primary = compositor->swapchain_get_primary())
        size = compositor->swapchain_get_size( primary );

    ImGui::TextDisabled( "%s   %dx%d", vsync ? "VSync on" : "VSync off", size.x, size.y );
}

} // namespace sea::editor
