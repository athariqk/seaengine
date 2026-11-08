// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: editor_panel.cpp

#include "editor_panel.h"

namespace sea::editor {

void EditorPanel::draw_window( nc::Scene& p_scene )
{
    pre_begin( p_scene );

    if (is_visible) {
        bool drawn = ImGui::Begin( title.c_str(), is_closable ? &is_visible : nullptr, window_flags() );
        if (drawn) {
            draw_contents( p_scene );
        } else {
            on_collapsed( p_scene );
        }
        ImGui::End();
    }

    post_end( p_scene );
}

} // namespace sea::editor
