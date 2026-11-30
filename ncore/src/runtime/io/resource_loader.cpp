// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_loader.cpp

#include <algorithm>
#include <filesystem>

#include <ncore/runtime/io/pack_manifest.h>
#include <ncore/runtime/io/resource_loader.h>
#include <ncore/runtime/io/resource_pack.h>
#include <ncore/utils/log.h>
#include <ncore/utils/math.h>
#include <utils/profiler.h>

namespace nc {

ResourceLoader::ResourceLoader( Scene& p_scene )
{
    asset_root = std::filesystem::current_path() / "data";

    FileSystemPath man_path = asset_root / "manifest.txt";
    if (NC_FAILED( pack_manifest.parse( man_path ) )) {
        NC_LOG_ERROR_C( log::IO, "Failed to mount packs from '{}'", man_path.string() );
    }
}

FileSystemPath ResourceLoader::get_asset_root() const
{
    return asset_root;
}

RID ResourceLoader::load( const DataPath& p_path, bool p_skip_cache )
{
    NC_ZONE_COLOR( "ResourceLoader::load", NC_COLOR_RESOURCE );
    NC_FAIL_MSG_RETVAL(
        p_path.is_valid(), RID(), std::format( "Direct non-data:// path load is not supported: {}", p_path ).c_str()
    );

    auto cached           = path_map.find( p_path );
    const bool has_cached = cached != path_map.end();
    if (!p_skip_cache && has_cached) {
        NC_LOG_TRACE_C( log::IO, "load: cache HIT, RID={} filepath={}", cached->second.value, cached->first );
        auto ref = cache.get( cached->second );
        NC_VERIFY( ref );
        LoadEvent e;
        e.handle    = cached->second;
        e.format_id = ( *ref )->get_format_id();
        events.push( e );
        return cached->second;
    }

    // Cycle guard
    if (!loading.insert( p_path ).second) {
        NC_LOG_WARN_C( log::IO, "load: recursive load of '{}' ignored", p_path );
        return RID();
    }
    struct LoadingScope {
        HashSet<DataPath>& set;
        const DataPath& key;
        ~LoadingScope()
        {
            set.erase( key );
        }
    } loading_scope{ loading, p_path };

    const RID replaced = has_cached ? cached->second : RID();

    Ref<IResource> resource;
    auto pack_name  = p_path.get_directory_at( 0 );
    auto entry_name = p_path.get_relative_path( 1 );
    auto pack       = pack_manifest.find_package( pack_name );
    NC_FAIL_MSG_RETVAL( pack, RID(), std::format( "No pack resolution for: {}", p_path ).c_str() );
    Error lerr = pack->load( entry_name, resource );
    if (NC_FAILED( lerr )) {
        NC_LOG_ERROR_C(
            log::IO, "{} failed loading entry '{}': {}", pack->get_filename(), entry_name, get_error_string( lerr )
        );
        return RID();
    }
    NC_VERIFY( resource );

    resource->set_path( p_path );
    resource->on_loaded();

    auto handle = cache.acquire();
    auto entry  = cache.get( handle );
    *entry      = resource;

    path_map[p_path]        = handle;
    handles[resource.get()] = handle;

    NC_LOG_DEBUG_C(
        log::IO, "Loaded {} from '{}', RID={} ({} KB)", resource->get_class_name(), p_path, handle.value,
        math::bytes_to_kb( resource->get_size_bytes() )
    );

    LoadEvent e;
    e.handle    = handle;
    e.format_id = resource->get_format_id();
    e.replaced  = replaced;
    events.push( e );

    return handle;
}

RID ResourceLoader::find( const DataPath& p_path ) const
{
    const auto it = path_map.find( p_path );
    return it == path_map.end() ? RID() : it->second;
}

RID ResourceLoader::find_handle( const IResource* p_resource ) const
{
    if (!p_resource)
        return RID();
    const auto it = handles.find( p_resource );
    return it == handles.end() ? RID() : it->second;
}

void ResourceLoader::unload_resource( RID p_rid )
{
    if (!p_rid.is_valid())
        return;

    auto entry = cache.get( p_rid );
    if (!entry)
        return;

    DataPath dp = ( *entry )->get_path();
    if (dp.is_valid()) {
        path_map.erase( dp );
    }
    handles.erase( ( *entry ).get() );

    cache.release( p_rid );
}

void ResourceLoader::unload_all()
{
    cache.release_all();
    path_map.clear();
    handles.clear();
    loading.clear();
}

Ref<IResource> ResourceLoader::get( RID p_rid )
{
    auto entry = cache.get( p_rid );
    if (!entry)
        return nullptr;
    return *entry;
}

const ResourceLoader::Event* ResourceLoader::peek_event() const
{
    return events.peek();
}

bool ResourceLoader::poll_event( ResourceLoader::Event* p_event )
{
    auto removed = events.pop();
    if (removed) {
        *p_event = *removed;
    }
    return removed;
}

} // namespace nc
