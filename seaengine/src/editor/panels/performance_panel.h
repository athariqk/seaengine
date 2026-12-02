// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: performance_panel.h

#pragma once

#include "editor_panel.h"

namespace sea::editor {

class Editor;

/**
 * @brief Floating viewport overlay with FPS, frame-time history and GPU stats.
 */
class PerformancePanel final : public EditorPanel {
public:
    static constexpr const char* TITLE = "Performance";

    PerformancePanel( const Editor& p_editor NC_LIFETIME_BOUND, bool p_visible );

    void draw_contents( nc::Scene& p_scene ) override;
    ImGuiWindowFlags window_flags() const override;
    void pre_begin( nc::Scene& p_scene ) override;

private:
    static constexpr float OVERLAY_MARGIN    = 12.0f;
    static constexpr float FALLBACK_Y_OFFSET = 48.0f; // clear the toolbar strip before the layout exists
    static constexpr float GRAPH_WIDTH       = 240.0f;
    static constexpr float GRAPH_HEIGHT      = 48.0f;
    static constexpr float MIN_GRAPH_MAX_MS  = 33.3f;
    static constexpr double DISPLAY_INTERVAL = 0.25;
    static constexpr double SMOOTHING_SEC    = 0.25;
    static constexpr int HISTORY_SIZE        = 120;

    void sample( double p_delta_time );
    void refresh_display( double p_delta_time );

private:
    const Editor& editor;

    float history[HISTORY_SIZE] = {};
    int history_head            = 0; // next write slot
    int history_count           = 0;

    double ema_ms         = 0.0;
    double display_timer  = 0.0;
    double display_ms     = 0.0;
    double display_fps    = 0.0;
    double display_avg_ms = 0.0;
    double display_max_ms = 0.0;
};

} // namespace sea::editor
