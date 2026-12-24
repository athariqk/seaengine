// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_loader.cpp

#include <utility>

#include <ncore/filesystem/filesystem.h>
#include <ncore/services/io/resource_factory.h>
#include <ncore/services/io/resource_format_binary.h>
#include <ncore/services/io/resource_loader.h>
#include <ncore/utils/log.h>
#include <utils/profiler.h>

namespace nc {

namespace {

fs::Path append_format_extension( const fs::Path& p_path, const ResourceTypeId& p_id )
{
    if (!p_id.is_valid())
        return fs::Path();

    const String ext      = p_id.to_string();
    const StringView main = p_path.get_main();
    String candidate( main.data(), main.size() );
    candidate.push_back( '.' );
    candidate.append( ext.data(), ext.size() );
    return fs::Path( candidate );
}

} // namespace

Error ResourceLoader::init( const Ref<ConfigFile>& p_cfg_file )
{
    register_loader( Ref<ResourceFormatLoaderBinary>::create() );
    return Error::OK;
}

void ResourceLoader::shutdown()
{
    unload_all();
}

RID ResourceLoader::load( const fs::Path& p_path, LoadMode p_mode, const ResourceTypeId& p_type )
{
    NC_ZONE_COLOR( "ResourceLoader::load", NC_COLOR_RESOURCE );

    const Operation op = load_internal( p_path, p_mode, p_type );
    if (!op.handle.is_valid())
        return RID();

    auto resource                = get( op.handle );
    const ResourceTypeId type_id = resource ? resource->get_resource_type() : ResourceTypeId();

    // Best-effort re-install on CACHED
    if (resource && p_mode == LoadMode::CACHED)
        try_install( *resource );

    if (op.refreshed) {
        ReloadEvent e;
        e.handle  = op.handle;
        e.type_id = type_id;
        _events.push( e );
    } else {
        LoadEvent e;
        e.handle   = op.handle;
        e.replaced = op.replaced;
        e.type_id  = type_id;
        _events.push( e );
    }
    return op.handle;
}

void ResourceLoader::drop_slot( RID p_rid )
{
    if (!p_rid.is_valid())
        return;

    if (auto slot = _cache.get( p_rid ); slot && *slot)
        _handles.erase( slot->get() );

    if (_cache.release( p_rid ) && _live_count > 0)
        --_live_count;
}

void ResourceLoader::unload_resource( RID p_rid )
{
    if (!p_rid.is_valid())
        return;

    auto slot = _cache.get( p_rid );
    if (!slot)
        return;

    if (*slot) {
        auto path = ( *slot )->get_path();
        if (path.is_valid()) {
            auto it = _records.find( path );
            if (it != _records.end() && it->second.handle == p_rid) {
                it->second.handle = RID();
                it->second.state  = ResourceState::UNLOADED;
                it->second.error  = Error::OK;
            }
        }
        _handles.erase( slot->get() );
    }

    if (_cache.release( p_rid ) && _live_count > 0)
        --_live_count;
}

void ResourceLoader::unload_all()
{
    _cache.release_all();
    _live_count = 0;
    _records.clear();
    _handles.clear();
}

Ref<IResource> ResourceLoader::get( RID p_rid )
{
    auto slot = _cache.get( p_rid );
    if (!slot)
        return nullptr;
    return *slot;
}

RID ResourceLoader::find( const fs::Path& p_path ) const
{
    const fs::Path path = resolve_path( p_path, ResourceTypeId() );
    auto it             = _records.find( path );
    if (it == _records.end())
        return RID();
    return it->second.state == ResourceState::READY ? it->second.handle : RID();
}

RID ResourceLoader::find_handle( const IResource* p_resource ) const
{
    if (!p_resource)
        return RID();

    auto it = _handles.find( p_resource );
    return it == _handles.end() ? RID() : it->second;
}

void ResourceLoader::register_loader( const Ref<IResourceFormatLoader>& p_loader )
{
    NC_FAIL_MSG_RET( _num_loaders < MAX_LOADERS, "Reached number of max loaders, won't register" );
    _loaders[_num_loaders++] = p_loader;
}

size_t ResourceLoader::get_resource_count() const
{
    return _live_count;
}

const ResourceLoader::Event* ResourceLoader::peek_event() const
{
    return _events.peek();
}

bool ResourceLoader::poll_event( ResourceLoader::Event* p_event )
{
    auto removed = _events.pop();
    if (removed) {
        *p_event = *removed;
    }
    return removed;
}

// ------------------------------------------------------------------

fs::Path ResourceLoader::resolve_path( const fs::Path& p_path, const ResourceTypeId& p_expected_format ) const
{
    if (!p_path.is_valid() || !p_path.is_file_path())
        return p_path;

    FileSystem* filesystem = FileSystem::get();
    if (!filesystem || !filesystem->is_initialized())
        return p_path;

    DynamicArray<ResourceTypeId> formats;
    ResourceFactory::get()->get_registered_types( formats );

    // An explicit compiled artifact path already carries a format extension.
    const StringView ext = p_path.get_extension();
    if (!ext.empty()) {
        for (const ResourceTypeId& id : formats) {
            const String id_ext = id.to_string();
            if (ext == StringView( id_ext.data(), id_ext.size() ) && filesystem->exists( p_path ))
                return p_path;
        }
    }

    auto try_format = [&]( const ResourceTypeId& p_format ) -> fs::Path {
        if (!p_format.is_valid())
            return fs::Path();
        const fs::Path candidate = append_format_extension( p_path, p_format );
        if (candidate.is_valid() && filesystem->exists( candidate ))
            return candidate;
        return fs::Path();
    };

    // A typed load only accepts its own format: never substitute a different
    // resource type just because its artifact happens to exist at the same path.
    if (p_expected_format.is_valid()) {
        if (const fs::Path candidate = try_format( p_expected_format ); candidate.is_valid())
            return candidate;
        return p_path;
    }

    for (const ResourceTypeId& id : formats) {
        if (const fs::Path candidate = try_format( id ); candidate.is_valid())
            return candidate;
    }

    // Preserve the original path for raw loaders and untouched callers.
    return p_path;
}

bool ResourceLoader::try_load( const fs::Path& p_path, Ref<IResource>& p_out, ResourceHeader& p_header )
{
    for (int i = 0; i < _num_loaders; ++i) {
        if (!_loaders[i])
            continue;

        p_out = _loaders[i]->load( p_path, &p_header );
        if (p_out)
            return true;
    }
    return false;
}

ResourceLoader::Operation
ResourceLoader::load_internal( const fs::Path& p_path, LoadMode p_mode, const ResourceTypeId& p_expected_format )
{
    Operation op;

    if (!p_path.is_valid()) {
        op.error = Error::ERR_INVALID_PARAMETER;
        NC_LOG_ERROR_C( log::IO, "'{}' is not a valid 'data/' path", p_path );
        return op;
    }

    const fs::Path path = resolve_path( p_path, p_expected_format );
    if (path != p_path)
        NC_LOG_DEBUG_C( log::IO, "Resolved resource path '{}' to '{}'", p_path, path );

    if (auto it = _records.find( path ); it != _records.end()) {
        Record& existing = it->second;

        // An in-flight record means a dependency chain points back at itself. Applies to every mode.
        if (existing.state == ResourceState::QUEUED || existing.state == ResourceState::LOADING ||
            existing.state == ResourceState::WAITING_INSTALL) {
            op.error = Error::ERR_NOT_SUPPORTED;
            NC_LOG_WARN_C( log::IO, "recursive dependency on '{}' ignored", path );
            return op;
        }

        if (existing.state == ResourceState::READY) {
            if (p_mode == LoadMode::CACHED) {
                op.handle = existing.handle;
                return op;
            }
            if (p_mode == LoadMode::REFRESH) {
                if (Ref<IResource> live = get( existing.handle ))
                    return refresh_live( path, existing, live );
                unload_resource( existing.handle ); // READY but the slot is gone: start over
            }
            // REPLACE falls through; load_new() retires the old slot.
        }
    }

    // References into a node-based map stay valid across rehashes, so holding
    // the record while install dependencies load (and recurse) is safe.
    Record& record = _records[path];
    return load_new( path, record, p_mode );
}

ResourceLoader::Operation ResourceLoader::load_new( const fs::Path& p_path, Record& p_record, LoadMode p_mode )
{
    Operation op;

    // Only REPLACE arrives here with a live object: READY returns early for CACHED, and REFRESH
    // either refreshes in place or unloads the stale record first.
    const RID replaced    = p_record.handle;
    const bool replacing  = replaced.is_valid();
    const Record previous = p_record;

    p_record.path   = p_path;
    p_record.error  = Error::OK;
    p_record.header = {};
    p_record.state  = ResourceState::QUEUED;

    Ref<IResource> resource;
    ResourceHeader header;
    if (!try_load( p_path, resource, header )) {
        if (replacing) {
            // The old object was never touched; keep it READY and reachable.
            p_record = previous;
            NC_LOG_ERROR_C( log::IO, "'{}': replacement failed to load, keeping the existing resource", p_path );
        } else {
            p_record.state = ResourceState::FAILED;
            p_record.error = Error::ERR_FILE_CORRUPT;
        }
        op.error = Error::ERR_FILE_CORRUPT;
        return op;
    }

    p_record.state = ResourceState::LOADING;

    // Drop the previous slot (and its reverse lookup) first so the new one cannot collide with it.
    // Live Ref<T> holders keep the old object alive; the pool slot is simply recycled.
    if (replacing)
        drop_slot( replaced );

    resource->set_path( p_path );

    const RID handle = _cache.acquire( resource );
    ++_live_count;
    _handles[resource.get()] = handle;

    p_record.handle = handle;
    p_record.header = header;
    op.replaced     = replaced;

    p_record.state = ResourceState::WAITING_INSTALL;
    if (!load_install_deps( p_record, true )) {
        _handles.erase( resource.get() );
        if (_cache.release( handle ) && _live_count > 0)
            --_live_count;
        p_record.handle = RID();
        op.error        = p_record.error;
        return op;
    }

    resource->on_loaded();
    try_install( *resource );
    p_record.state = ResourceState::READY;

    op.handle = handle;
    NC_LOG_DEBUG_C( log::IO, "Loaded {} from '{}', RID={}", resource->get_class_name(), p_path, handle.value );
    return op;
}

ResourceLoader::Operation
ResourceLoader::refresh_live( const fs::Path& p_path, Record& p_record, Ref<IResource>& p_live )
{
    Operation op;

    // The record stays READY the whole time: the live object remains valid and findable if this fails.
    Ref<IResource> source;
    ResourceHeader header;
    if (!try_load( p_path, source, header )) {
        NC_LOG_ERROR_C( log::IO, "reload: failed to re-read '{}'", p_path );
        op.error = Error::ERR_FILE_CORRUPT;
        return op;
    }

    if (!p_live->refresh_from( source.get() )) {
        NC_LOG_ERROR_C( log::IO, "reload: '{}' could not be refreshed in place", p_path );
        op.error = Error::ERR_NOT_SUPPORTED;
        return op;
    }

    p_record.header = header;

    // The CPU state is already refreshed, so a dependency failure is logged, not fatal.
    load_install_deps( p_record, false );

    p_live->mark_reloaded();
    try_install( *p_live );

    op.handle    = p_record.handle;
    op.refreshed = true;
    NC_LOG_INFO_C( log::IO, "Reloaded '{}' in place (RID={})", p_path, op.handle.value );
    return op;
}

void ResourceLoader::try_install( IResource& p_resource )
{
    if (_app_ctx)
        p_resource.install( *_app_ctx );
}

bool ResourceLoader::load_install_deps( Record& p_record, bool p_fatal )
{
    for (const fs::Path& dependency : p_record.header.install_dependencies) {
        if (!dependency.is_valid())
            continue;

        const fs::Path dependency_path = resolve_path( dependency, ResourceTypeId() );
        if (dependency_path == p_record.path)
            continue;

        const Operation dependency_op = load_internal( dependency_path, LoadMode::CACHED, ResourceTypeId() );
        if (dependency_op.handle.is_valid())
            continue;

        if (!p_fatal) {
            NC_LOG_WARN_C( log::IO, "'{}': install dependency '{}' failed to load", p_record.path, dependency );
            continue;
        }

        p_record.state = ResourceState::FAILED;
        p_record.error = dependency_op.error != Error::OK ? dependency_op.error : Error::ERR_FILE_NOT_FOUND;
        NC_LOG_ERROR_C(
            log::IO, "'{}': install dependency '{}' failed to load, resource marked failed", p_record.path, dependency
        );
        return false;
    }

    return true;
}

} // namespace nc
