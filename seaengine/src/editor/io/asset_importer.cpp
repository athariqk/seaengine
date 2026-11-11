// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: asset_importer.cpp

#include "asset_importer.h"

#include <chrono>
#include <filesystem>
#include <string>

#include <ncore/core/errors.h>
#include <ncore/services/io/asset_service.h>
#include <ncore/utils/log.h>

namespace sea::editor {

AssetImporter::AssetImporter() = default;

AssetImporter::~AssetImporter()
{
    shutdown();
}

void AssetImporter::shutdown()
{
    {
        std::lock_guard<std::mutex> lock( mutex );
        shutting_down = true;
    }
    cv.notify_all();

    if (worker.joinable())
        worker.join();

    std::lock_guard<std::mutex> lock( mutex );
    pending_queue.clear();
    ready_queue.clear();
    in_flight_path.clear();
    in_flight_superseded = false;
}

void AssetImporter::init( nc::AssetService& p_assets, AssetPaths p_paths, IAssetImportSink& p_sink )
{
    assets = &p_assets;
    paths  = std::move( p_paths );
    sink   = &p_sink;

    {
        std::lock_guard<std::mutex> lock( mutex );
        shutting_down = false;
    }

    worker = std::jthread( [this]() {
        for (;;) {
            PendingJob job;
            {
                std::unique_lock<std::mutex> lock( mutex );
                cv.wait( lock, [this] { return shutting_down || !pending_queue.empty(); } );
                if (shutting_down && pending_queue.empty())
                    return;
                job = std::move( pending_queue.front() );
                pending_queue.erase( pending_queue.begin() );
                in_flight_path       = job.path;
                in_flight_superseded = false;
            }

            auto result = job.hash_only ? hash_source( job.path ) : compile_file( job.path );

            {
                std::lock_guard<std::mutex> lock( mutex );
                in_flight_path.clear();

                // The source changed again while this compile was running. That
                // edit is what the user is waiting for, so keep the newest state
                // and discard the now-stale result instead of reloading it (and
                // instead of queueing another full compile on top).
                if (in_flight_superseded) {
                    in_flight_superseded = false;
                    pending_queue.insert( pending_queue.begin(), PendingJob{ job.path, /*hash_only=*/false } );
                    continue;
                }

                results[job.path] = result;
                ready_queue.push_back( std::move( result ) );
            }
        }
    } );

    NC_LOG_INFO_C(
        nc::log::IO, "AssetImporter: {} source dirs, {} shader search paths", paths.source_dirs.size(),
        paths.search_paths.size()
    );
}

void AssetImporter::enqueue( nc::StringView p_asset_path )
{
    enqueue_job( p_asset_path, /*hash_only=*/false );
}

void AssetImporter::enqueue_hash( nc::StringView p_asset_path )
{
    enqueue_job( p_asset_path, /*hash_only=*/true );
}

void AssetImporter::enqueue_job( nc::StringView p_asset_path, bool hash_only )
{
    if (p_asset_path.empty() || !ready())
        return;

    const nc::String key( p_asset_path.data(), p_asset_path.size() );

    {
        std::lock_guard<std::mutex> lock( mutex );
        for (auto& job : pending_queue) {
            if (job.path != key)
                continue;
            // A compile request supersedes a pending hash-only request.
            job.hash_only = job.hash_only && hash_only;
            return;
        }

        // Already working on this path: the in-flight compile result already
        // carries a fresh hash, so a hash-only request has nothing left to do.
        // A compile request means the source moved on — remember that and
        // re-run once when the current job finishes. Queueing a second full
        // compile would make every save during a long shader compile pay the
        // whole compile again.
        if (in_flight_path == key) {
            if (!hash_only)
                in_flight_superseded = true;
            return;
        }

        pending_queue.push_back( PendingJob{ key, hash_only } );
    }
    cv.notify_one();

    if (sink)
        sink->on_import_started( key );
}

void AssetImporter::pump()
{
    nc::DynamicArray<AssetImportResult> done;
    {
        std::lock_guard<std::mutex> lock( mutex );
        done.swap( ready_queue );
    }

    if (!sink)
        return;

    for (const auto& result : done)
        sink->on_import_finished( result );
}

int AssetImporter::get_pending()
{
    std::lock_guard<std::mutex> lock( mutex );
    const int in_flight = in_flight_path.empty() ? 0 : 1;
    return static_cast<int>( pending_queue.size() + ready_queue.size() ) + in_flight;
}

bool AssetImporter::busy()
{
    std::lock_guard<std::mutex> lock( mutex );
    return !pending_queue.empty() || !ready_queue.empty() || !in_flight_path.empty();
}

bool AssetImporter::last_result( nc::StringView p_asset_path, AssetImportResult& out )
{
    std::lock_guard<std::mutex> lock( mutex );
    const auto it = results.find( nc::String( p_asset_path.data(), p_asset_path.size() ) );
    if (it == results.end())
        return false;
    out = it->second;
    return true;
}

AssetImportResult AssetImporter::compile_file( nc::StringView p_asset_path )
{
    const auto start = std::chrono::steady_clock::now();
    const nc::String key( p_asset_path.data(), p_asset_path.size() );

    auto finish = [&]( bool p_ok, nc::String p_message ) {
        AssetImportResult result;
        result.path    = key;
        result.ok      = p_ok;
        result.message = std::move( p_message );
        result.ms      = std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - start ).count();
        return result;
    };

    nc::String source;
    if (!find_source( key, paths, source ))
        return finish( false, "raw source not found in the configured source dirs" );

    const std::filesystem::path compiled =
        std::filesystem::path( paths.asset_root.c_str() ) / ( std::string( key.c_str() ) + ".bin" );
    const std::string temp = compiled.string() + ".tmp";

    std::error_code ec;
    std::filesystem::remove( temp, ec );

    if (assets->compile( source, nc::String( temp.c_str() ), paths.search_paths, true ) != nc::Error::OK) {
        std::filesystem::remove( temp, ec );
        return finish( false, "compile failed (see Logs)" );
    }

    std::filesystem::remove( compiled, ec );
    std::filesystem::rename( temp, compiled, ec );
    if (ec) {
        std::filesystem::remove( temp, ec );
        return finish( false, "failed to replace " + nc::String( compiled.string().c_str() ) );
    }

    // Hash the source on the worker (the expensive part). Shaders/materials
    // hash their #include tree; every other kind hashes its bytes.
    auto result = finish( true, "" );
    compute_source_info( source, result );
    NC_LOG_INFO_C( nc::log::IO, "Compiled '{}' in {:.1f} ms", key, result.ms );
    return result;
}

void AssetImporter::compute_source_info( const nc::String& source, AssetImportResult& result )
{
    const bool has_includes = source.ends_with( ".slang" );
    result.source_hash      = has_includes ? hash_source_tree( source.c_str(), paths ) : hash_file( source.c_str() );

    std::error_code ec;
    result.source_mtime = std::filesystem::last_write_time( source.c_str(), ec ).time_since_epoch().count();
    ec.clear();
    result.source_size = std::filesystem::file_size( source.c_str(), ec );
}

AssetImportResult AssetImporter::hash_source( nc::StringView p_asset_path )
{
    const auto start = std::chrono::steady_clock::now();
    const nc::String key( p_asset_path.data(), p_asset_path.size() );

    auto finish = [&]( bool p_ok, nc::String p_message ) {
        AssetImportResult result;
        result.path    = key;
        result.ok      = p_ok;
        result.message = std::move( p_message );
        result.ms      = std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - start ).count();
        result.hash_only = true;
        return result;
    };

    nc::String source;
    if (!find_source( key, paths, source ))
        return finish( false, "raw source not found in the configured source dirs" );

    auto result = finish( true, "" );
    compute_source_info( source, result );
    return result;
}

} // namespace sea::editor
