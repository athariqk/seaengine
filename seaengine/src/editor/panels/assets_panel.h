// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: assets_panel.h

#pragma once

#include "editor_panel.h"

namespace sea::editor {

/**
 * @brief Asset browser for asset previews, reload, and reimport.
 */
class AssetsPanel final : public EditorPanel {
public:
    AssetsPanel();
    ~AssetsPanel() override = default;

    void draw_contents( nc::Scene& p_scene ) override;
};

} // namespace sea::editor
