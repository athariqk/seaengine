// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_loader.h

#pragma once

#include <concepts>
#include <utility>
#include <variant>

#include <ncore/filesystem/path.h>
#include <ncore/foundation/collection.h>
#include <ncore/foundation/errors.h>
#include <ncore/services/service.h>

#include "resource.h"
#include "resource_header.h"

namespace nc {

class Scene;

/**
 * @brief Loads one resource format (or family of formats) from a file.
 */
class NCAPI IResourceFormatLoader : public RefCounted {
    NCLASS( IResourceFormatLoader, RefCounted )

public:
    /**
     * @brief Load the artifact at p_path.
     *
     * @param p_header Optional out-parameter receiving the artifact header. The
     * loader uses it to discover install dependencies before it hands the resource back.
     */
    virtual Ref<IResource> load( const fs::Path& p_path, ResourceHeader* p_header = nullptr ) = 0;

    /**
     * @brief Whether this loader can produce `p_format_id`.
     */
    virtual bool is_handling_format( const ResourceTypeId& p_format_id ) const = 0;

    /**
     * @brief Append the install dependencies recorded in the artifact at `p_path`.
     */
    virtual void get_dependencies( const fs::Path& p_path, DynamicArray<fs::Path>& p_dependencies ) = 0;
};

/**
 * @brief Lifecycle of a resource record.
 *
 * `QUEUED -> LOADING -> WAITING_INSTALL -> READY`, or `FAILED` at any step. A
 * record only reaches `READY` once every install dependency is `READY` and the
 * resource's install step has been attempted, so a consumer never observes a
 * half-installed resource.
 */
enum class ResourceState : uint8_t {
    UNLOADED = 0,
    QUEUED,
    LOADING,
    WAITING_INSTALL,
    READY,
    FAILED,
};

/**
 * @brief ResourceLoader handles runtime resource loading and subsequent caching.
 */
class NCAPI ResourceLoader : public IService {
    NCLASS( ResourceLoader, IService )

public:
    struct LoadEvent {
        RID handle;
        ResourceTypeId type_id;
        RID replaced = 0; // previous handle when this load was a LoadMode::REPLACE.
    };

    struct ReloadEvent {
        RID handle;
        ResourceTypeId type_id;
    };

    using Event = std::variant<LoadEvent, ReloadEvent>;

    enum class LoadMode : uint8_t {
        /**
         * @brief Return the loaded resource if there is one (default).
         */
        CACHED,
        /**
         * @brief Load a fresh object into a new slot.
         *
         * The old RID is retired, and a LoadEvent carries it in `replaced`.
         */
        REPLACE,
        /**
         * @brief Load fresh data into the live object.
         *
         * Its RID stays valid, and a ReloadEvent is emitted.
         * If nothing is loaded yet this is a normal load.
         */
        REFRESH
    };

    static constexpr int MAX_LOADERS = 64;

public:
    ResourceLoader() = default;
    explicit ResourceLoader( AppContext* p_app_ctx ) : _app_ctx( p_app_ctx ) {}

    Error init( const Ref<ConfigFile>& p_cfg_file ) override;
    void shutdown() override;

    /**
     * @brief Loads a resource format from disk at given path and
     * caches the result in memory by filepath. Standard stuff.
     *
     * Blocks execution of the calling thread until load, install dependencies,
     * and the resource's install step complete.
     *
     * @param p_path The source path to resource on-disk.
     * @param p_mode How to treat an already-loaded resource. See LoadMode. If a REPLACE fails,
     * the previously loaded resource is kept.
     * @param p_type Restricts source-path resolution to this resource format. Empty accepts any.
     *
     * @return Stable opaque handle as RID. Use get(RID) to access it.
     */
    RID load( const fs::Path& p_path, LoadMode p_mode, const ResourceTypeId& p_type = ResourceTypeId() );

    /**
     * @brief Resolve a path to its cached RID without emitting a LoadEvent.
     * @return The cached handle, or an empty RID if absent.
     */
    RID find( const fs::Path& p_path ) const;

    /**
     * @brief Reverse lookup: the cache handle a live resource was loaded as.
     *
     * Used to persist a Ref<T> whose resource has no asset path (created in
     * memory). The RID is process-local and only resolves while this loader is
     * alive.
     * @return The cached handle, or an empty RID for resources this loader did
     *         not create (or after they were unloaded).
     */
    RID find_handle( const IResource* p_resource ) const;

    void unload_resource( RID p_rid );
    void unload_all();

    /**
     * @brief Resolve loaded IResource instance by RID.
     */
    Ref<IResource> get( RID p_rid );

    /**
     * @brief Register an additional format loader.
     */
    void register_loader( const Ref<IResourceFormatLoader>& p_loader );

    size_t get_resource_count() const;

    /**
     * @brief Peek an event from queue, does not pull it.
     */
    const Event* peek_event() const;
    /**
     * @brief Pull (remove) events from queue into the event ptr param.
     * Systems can use this to pump_events for pending events.
     */
    bool poll_event( Event* p_event );

    template<std::derived_from<IResourceFormatLoader> T, typename... TArgs>
        requires( std::constructible_from<T, TArgs...> )
    void register_loader( TArgs&&... args )
    {
        register_loader( Ref<T>::create( std::forward<TArgs>( args )... ) );
    }

    /**
     * @brief Loads a resource format from disk at given path and
     * caches the result in memory by filepath. Standard stuff.
     *
     * Blocks execution of the calling thread until load, install dependencies,
     * and the resource's install step complete.
     *
     * This is equivalent to load( p_path, T::get_static_resource_type(), p_mode )
     * and then calling get(RID) on the returned RID.
     *
     * @param p_path The source path to resource on-disk.
     * @param p_mode How to treat an already-loaded resource. See LoadMode. If a REPLACE fails,
     * the previously loaded resource is kept.
     *
     * @return Typed reference to the loaded resource or nullptr if failed.
     */
    template<class T>
    Ref<T> load( const fs::Path& p_path, LoadMode p_mode = LoadMode::CACHED )
    {
        RID handle = load( p_path, p_mode, T::get_static_resource_type() );
        return get<T>( handle );
    }

    /**
     * @brief Resolve loaded IResource instance by RID as a concrete type.
     */
    template<typename T>
    Ref<T> get( RID p_rid )
    {
        auto entry = get( p_rid );
        if (!entry)
            return nullptr;
        return entry.as<T>();
    }

private:
    /**
     * @brief Everything the loader knows about one resource identity.
     */
    struct Record {
        fs::Path path;
        RID handle;
        ResourceHeader header;
        ResourceState state = ResourceState::UNLOADED;
        Error error         = Error::OK;
    };

    /**
     * @brief Outcome of a load attempt.
     */
    struct Operation {
        RID handle;
        RID replaced;           // previous slot when a REPLACE retired a cached record
        bool refreshed = false; // true when a REFRESH updated the live object
        Error error    = Error::OK;
    };

    /**
     * @brief Resolve a requested path to its compiled artifact path.
     *
     * Tries the exact path when it already carries a registered compiled format
     * extension, then `<path>.<format-id>`. A typed load only tries its expected
     * format; an untyped load tries every registered resource format. Falls back
     * to the original path for raw loaders and untouched callers.
     */
    fs::Path resolve_path( const fs::Path& p_path, const ResourceTypeId& p_expected_format ) const;

    /**
     * @brief Ask every registered loader to produce the artifact at p_path.
     */
    bool try_load( const fs::Path& p_path, Ref<IResource>& p_out, ResourceHeader& p_header );

    Operation load_internal( const fs::Path& p_path, LoadMode p_mode, const ResourceTypeId& p_expected_format );
    Operation load_new( const fs::Path& p_path, Record& p_record, LoadMode p_mode ); // was load_missing
    Operation refresh_live( const fs::Path& p_path, Record& p_record, Ref<IResource>& p_live );
    bool load_install_deps( Record& p_record, bool p_fatal );
    void try_install( IResource& p_resource );
    void drop_slot( RID p_rid );

private:
    AppContext* _app_ctx = nullptr;

    RingBuffer<Event> _events;

    Array<Ref<IResourceFormatLoader>, MAX_LOADERS> _loaders;
    int _num_loaders = 0;

    RIDPool<Ref<IResource>> _cache;
    size_t _live_count = 0;
    HashMap<fs::Path, Record> _records;
    HashMap<const IResource*, RID> _handles;
};

} // namespace nc
