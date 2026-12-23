// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_pipeline.h - editor-side resource pipeline facade.

#pragma once

#include <memory>

#include <ncore/foundation/collection.h>
#include <ncore/foundation/string.h>

namespace nc {
class Scene;
} // namespace nc

namespace sea::editor {

/**
 * @brief Editor client for an owned `ncore-resourced --ipc` child process.
 *
 * Spawns the out-of-process resource server over framed stdio IPC, requests an
 * initial compile of every source, and refreshes already-cached resources in
 * place when a source finishes rebuilding.
 */
class ResourcePipeline {
public:
    struct Status {
        nc::String last_message;
        bool last_ok   = true;
        bool compiling = false;
        int pending    = 0;
        int compiled   = 0;
        int reloaded   = 0;
    };

    explicit ResourcePipeline( nc::Scene& p_scene );

    ~ResourcePipeline();

    ResourcePipeline( const ResourcePipeline& )            = delete;
    ResourcePipeline& operator=( const ResourcePipeline& ) = delete;

    /**
     * @brief Drain server output, apply events and trigger hot reloads.
     */
    void update();

    bool is_enabled() const;

    /**
     * @brief Start or stop the owned asset server process.
     */
    void set_enabled( bool p_enabled );

    /**
     * @brief Ask the server to force-rebuild every source (manual "reload all").
     */
    void reload_all();

    /**
     * @brief Ask the server to force-rebuild one source key.
     */
    void compile( const nc::String& p_source_key );

    /**
     * @brief Stop the resource server. Called before the editor goes away.
     */
    void stop();

    const Status& get_status() const
    {
        return _status;
    }

    /**
     * @brief Source keys, for the asset panel.
     */
    const nc::DynamicArray<nc::String>& get_sources() const
    {
        return _source_keys;
    }

    /**
     * @brief Output-root-relative compiled entry learned for a source (empty until known).
     */
    nc::StringView get_entry( const nc::String& p_source_key ) const;

    /**
     * @brief Configured source root, for display in the asset panel.
     */
    nc::StringView get_source_root() const;

    /**
     * @brief Configured output root, for display in the asset panel.
     */
    nc::StringView get_output_root() const;

private:
    nc::Scene& _scene;

    struct Impl;
    std::unique_ptr<Impl> _impl;

    nc::DynamicArray<nc::String> _source_keys;
    Status _status;
};

} // namespace sea::editor
