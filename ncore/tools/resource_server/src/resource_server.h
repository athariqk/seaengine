// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_server.h
//
// Adapted from Esoterica's ResourceServer:
// https://github.com/BobbyAnguelov/Esoterica/blob/main/Code/Applications/ResourceServer/ResourceServer.h
//
// The ncore version is a headless watcher -> compiler daemon. It keeps the
// watcher, request coalescing, worker pool and per-request status from the
// original, but drops the network server, publishing, recompilation blockers
// and monitoring UI.

#pragma once

#include <cstdint>
#include <filesystem>

#include <ncore/foundation/collection.h>
#include <ncore/foundation/errors.h>
#include <ncore/foundation/memory.h>
#include <ncore/services/service.h>
#include <ncore_tools/filesystem/watcher.h>
#include <ncore_tools/resources/compile_database.h>
#include <ncore_tools/resources/compiler_registry.h>

namespace nc {

class ResourceWorker;

enum class RequestOrigin : uint8_t {
    FILE_WATCHER,
    MANUAL,
    RECOMPILE_ALL,
};

enum class RequestStatus : uint8_t {
    PENDING,
    COMPILING,
    SUCCEEDED,
    FAILED,
};

/**
 * @brief One source file to compile.
 *
 * The source and output roots are the top-level authored data root and the
 * loose compiled output root; no pack segmentation is performed. A source at
 * `<source_root>/shaders/materials/water.slang` produces
 * `<output_root>/shaders/materials/water.slang.nmts` (the compiled extension
 * depends on its `<source>.descriptor` sidecar's `type`).
 */
struct CompileRequest {
    std::filesystem::path source;
    std::filesystem::path source_root;
    std::filesystem::path output_root;
    String key; // lowercased source-root-relative path, used for dedupe
    uint64_t task_id     = 0;
    RequestOrigin origin = RequestOrigin::FILE_WATCHER;
    RequestStatus status = RequestStatus::PENDING;
    double not_before    = 0.0;   // debounce gate
    double started_at    = 0.0;
    bool dirty           = false; // changed again while compiling
    bool force           = false; // rebuild even when the cache says up to date
    String log;                   // captured compiler output
    double duration_ms = 0.0;
};

/**
 * @brief Watches the source data root and compiles changed assets.
 */
class ResourceServer : public IService {
    NCLASS( ResourceServer, IService )

public:
    struct Settings {
        NC_PROPERTY() String source_root;   // Directory scanned for source assets.
        NC_PROPERTY() String output_root;   // Root for loose compiled files.
        NC_PROPERTY() String compiler_path; // Path to ncore-resourcec.
        NC_PROPERTY() String db_path;       // SQLite compilation database.
        NC_PROPERTY() int workers             = 2;
        NC_PROPERTY() double debounce_seconds = 0.15;
        NC_PROPERTY() bool force              = false; // rebuild even when the cache says up to date
    };

    struct Stats {
        int pending   = 0;
        int compiling = 0;
        int succeeded = 0;
        int failed    = 0;
    };

    /**
     * @brief One server event for external clients (IPC) or in-process callers.
     */
    struct Event {
        enum class Type : uint8_t {
            COMPILE_STARTED,
            COMPILE_FINISHED,
            SOURCES_CHANGED,
        };

        Type type = Type::COMPILE_STARTED;
        String key;
        String output;      // output-root-relative compiled artifact
        String diagnostics; // failure detail
        DynamicArray<String> sources;
        bool success = false;
        bool skipped = false;
    };

public:
    ResourceServer();
    ~ResourceServer();

    ResourceServer( const ResourceServer& )            = delete;
    ResourceServer& operator=( const ResourceServer& ) = delete;

    /**
     * @brief Validate the settings, create workers and start watching.
     */
    Error init( const Ref<ConfigFile>& p_cfg_file ) override;

    /**
     * @brief Poll the watcher, dispatch queued jobs and reap finished workers.
     */
    void update( double p_delta_time );

    /**
     * @brief Stop watching and terminate any running compiler processes.
     */
    void shutdown() override;

    bool is_running() const
    {
        return _running;
    }

    bool is_watching() const
    {
        return _watcher.is_watching();
    }

    /**
     * @brief Queue one source explicitly (still debounced/deduped).
     */
    void request_compile(
        const std::filesystem::path& p_source, RequestOrigin p_origin = RequestOrigin::MANUAL, bool p_force = false
    );

    /**
     * @brief Queue every source with a `<source>.descriptor` sidecar under the source root.
     */
    void request_compile_all( bool p_force = false );

    /**
     * @brief Queue a full rescan on the next update.
     */
    void request_rescan()
    {
        _rescan_requested = true;
    }

    const Stats& get_stats() const
    {
        return _stats;
    }

    /**
     * @brief Pop the oldest pending event, if any.
     */
    bool pop_event( Event& p_out );

    /**
     * @brief Source-root-relative keys of every sidecar-backed source.
     */
    const DynamicArray<String>& get_sources() const
    {
        return _sources;
    }

private:
    void update_filesystem_watcher();
    void process_pending_requests();
    void update_workers();

    /**
     * @brief Watcher entry point: handle a created/modified path (source or sidecar).
     */
    void handle_changed( const std::filesystem::path& p_path, RequestOrigin p_origin );

    /**
     * @brief Watcher entry point: drop the key and requeue dependents.
     */
    void handle_removed( const std::filesystem::path& p_path );

    /**
     * @brief Drop a source's record/output and optionally rebuild its dependents.
     */
    void handle_removed_source( const std::filesystem::path& p_source, bool p_requeue_dependents );

    /**
     * @brief Queue one source (assumes it exists and has a key).
     */
    void enqueue_one( const std::filesystem::path& p_source, RequestOrigin p_origin, bool p_force = false );

    /**
     * @brief Cold-cache dependency fanout: compile every sidecar source in the
     *        changed file's top-level directory once so include edges form.
     */
    void fan_out_cold( const std::filesystem::path& p_source, const String& p_key, RequestOrigin p_origin );

    void enqueue_all( bool p_force = false );

    size_t scan_directory( const std::filesystem::path& p_directory, RequestOrigin p_origin, bool p_force = false );

    /**
     * @brief Rescan sidecar-backed sources and emit SOURCES_CHANGED when the set changed.
     */
    void refresh_sources( bool p_force_event = false );

    bool source_key( const std::filesystem::path& p_source, String& p_key ) const;
    bool has_sidecar( const std::filesystem::path& p_source ) const;

    std::filesystem::path resolve_source_path( const std::filesystem::path& p_path ) const;

    void on_massive_change();

    bool recognizes_extension( const std::filesystem::path& p_path );

private:
    Settings _settings;
    tools::FileSystemWatcher _watcher;
    tools::ResourceCompileDatabase _database;

    DynamicArray<Ptr<ResourceWorker>> _workers;
    DynamicArray<CompileRequest> _pending;
    DynamicArray<Event> _events;

    tools::PlatformPath _source_root;
    tools::PlatformPath _output_root;
    tools::PlatformPath _compiler_path;
    tools::PlatformPath _db_path;

    // Top-level prefixes whose cold-start dependency scan already ran in this session.
    HashSet<String> _fanout_done;

    tools::ResourceCompilerRegistry _compiler_registry; // HACK: gotta need a way to discover recognized extensions
    DynamicArray<String> _sources;
    bool _sources_dirty = false;

    String _compiler_fingerprint;

    Stats _stats;
    bool _running          = false;
    bool _rescan_requested = false;
    bool _was_busy         = false;
    double _now            = 0.0;
};

} // namespace nc
