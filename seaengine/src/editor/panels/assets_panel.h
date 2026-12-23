// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: assets_panel.h

#pragma once

#include "editor_panel.h"

namespace sea::editor {

class ResourcePipeline;

/**
 * @brief Asset browser for asset previews, reload, and reimport.
 */
class ResourceBrowserPanel final : public EditorPanel {
public:
    explicit ResourceBrowserPanel( ResourcePipeline& p_pipeline );
    ~ResourceBrowserPanel() override = default;

    void draw_contents( nc::Scene& p_scene ) override;

private:
    ResourcePipeline& _pipeline;
};

} // namespace sea::editor
