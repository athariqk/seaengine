// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: assets_panel.cpp

#include "assets_panel.h"

namespace sea::editor {

AssetsPanel::AssetsPanel() : EditorPanel( "Data", DockSlot::LEFT_LOWER ) {}

void AssetsPanel::draw_contents( nc::Scene& p_scene )
{
    ImGui::Text( "TODO: implement asset browser and hot-reloading" );
}

} // namespace sea::editor
