// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: asset_compiler.cpp

#include "asset_compiler.h"

#include <algorithm>
#include <chrono>
#include <filesystem>

#include <ncore/runtime/io/resource_pack.h>
#include <ncore/utils/log.h>

namespace nc {

NC_IMPLEMENT_CLASS( AssetCompiler, Object )
NC_IMPLEMENT_CLASS( IAssetFormatCompiler, RefCounted )

void AssetCompiler::register_compiler( const Ref<IAssetFormatCompiler>& p_compiler )
{
    NC_FAIL_MSG_RET( num_compilers < MAX_COMPILERS, "Reached number of max compilers, won't register" );
    compilers[num_compilers++] = std::move( p_compiler );
}

static String get_extension( const StringView path )
{
    auto dot_pos = path.rfind( '.' );
    if (dot_pos == StringView::npos)
        return {};
    String ext( path.substr( dot_pos ) );
    std::transform( ext.begin(), ext.end(), ext.begin(), ::tolower );
    return ext;
}

Error AssetCompiler::compile_pack( const FileSystemPath& p_root, const FileSystemPath& p_pak_path )
{
    std::error_code ec;
    FileSystemPath root( p_root );
    if (!std::filesystem::is_directory( root, ec )) {
        NC_LOG_ERROR_C( log::IO, "Pack source root is not a directory: {}", p_root.string() );
        return Error::ERR_FILE_NOT_FOUND;
    }

    FileSystemPath pak_path( p_pak_path );
    std::filesystem::create_directories( pak_path.parent_path(), ec );
    if (ec) {
        NC_LOG_ERROR_C( log::IO, "Failed to create output directory: {}", ec.message() );
        return Error::FAIL;
    }

    std::filesystem::remove( pak_path, ec );

    Ref<ResourcePack> pack;
    Error oerr = ResourcePack::open( pak_path, pack, /*writable*/ true );
    if (NC_FAILED( oerr )) {
        NC_LOG_ERROR_C( log::IO, "Failed to create pack '{}'", p_pak_path.string() );
        return oerr;
    }

    AssetImportContext ctx;
    ctx.root_path  = root_path;
    ctx.load       = nullptr;
    ctx.get        = nullptr;
    ctx.skip_cache = true;

    int compiled = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator( root, ec )) {
        if (!entry.is_regular_file())
            continue;

        String ext = get_extension( entry.path().string() );
        if (ext.empty())
            continue;

        auto handler = find_handler( ext );
        if (!handler)
            continue;

        std::string input_path = entry.path().string();
        NC_LOG_DEBUG_C( log::IO, "Compiling '{}'", input_path );

        auto start = std::chrono::steady_clock::now();

        Ref<IResource> resource;
        Error cerr = handler->compile( input_path, resource, ctx );
        if (NC_FAILED( cerr )) {
            NC_LOG_ERROR_C( log::IO, "Failed to compile '{}'", entry.path().string() );
            return NC_FAILED( cerr ) ? cerr : Error::FAIL;
        }

        if (!resource) {
            NC_LOG_INFO_C( log::IO, "Skipping '{}', no resource produced", entry.path().string() );
            continue;
        }

        FileSystemPath rel = std::filesystem::relative( entry.path(), root );
        rel.replace_extension( resource->get_format_id().to_string() );
        std::string entry_name = rel.generic_string();
        std::transform( entry_name.begin(), entry_name.end(), entry_name.begin(), ::tolower );

        Error serr = pack->save( entry_name, resource );
        if (NC_FAILED( serr )) {
            NC_LOG_ERROR_C( log::IO, "Failed to save '{}' into pack", entry_name );
            return serr;
        }

        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>( std::chrono::steady_clock::now() - start );
        NC_LOG_INFO_C( log::IO, "Compiled {}: '{}' ({} ms)", handler->get_format_name(), entry_name, ms.count() );
        ++compiled;
    }

    Error ferr = pack->flush();
    if (NC_FAILED( ferr )) {
        NC_LOG_ERROR_C( log::IO, "Failed to flush {}", pack->get_filename() );
        return ferr;
    }

    NC_LOG_INFO_C( log::IO, "Wrote {} entries to {}", compiled, pack->get_filename() );
    return Error::OK;
}

Ref<IAssetFormatCompiler> AssetCompiler::find_handler( StringView p_ext ) const
{
    for (int i = 0; i < num_compilers; ++i) {
        if (compilers[i] && compilers[i]->is_handling_extension( p_ext ))
            return compilers[i];
    }
    return nullptr;
}

} // namespace nc
