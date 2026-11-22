// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: asset_compiler.h

#pragma once

#include <filesystem>

#include <ncore/core/collection.h>
#include <ncore/object/object_info.h>

#include "asset_format_compiler.h"

namespace nc {

/**
 * @brief AssetCompiler provides asset compilation services.
 *
 * Raw assets are imported via IAssetFormatCompiler instances and written
 * into a ResourcePack (.pak) for runtime loading by ResourceLoader.
 */
class AssetCompiler : public Object {
    NCLASS( AssetCompiler, Object )

    static constexpr int MAX_COMPILERS = 64;

public:
    AssetCompiler( StringView p_root ) : root_path( p_root ) {}

    void register_compiler( const Ref<IAssetFormatCompiler>& p_compiler );

    /**
     * @brief Compile every handled file under p_root into p_pak_path.
     *
     * Recreates the pack (existing file is replaced). Entry names are the
     * path relative to p_root with the compiler's compiled extension.
     */
    Error compile_pack( const FileSystemPath& p_root, const FileSystemPath& p_pak_path );

    template<std::derived_from<IAssetFormatCompiler> T, typename... TArgs>
        requires( std::constructible_from<T, TArgs...> )
    void register_compiler( TArgs&&... args )
    {
        register_compiler( Ref<T>::create( std::forward<TArgs>( args )... ) );
    }

private:
    Ref<IAssetFormatCompiler> find_handler( StringView p_ext ) const;

private:
    FileSystemPath root_path;
    int num_compilers = 0;
    Array<Ref<IAssetFormatCompiler>, MAX_COMPILERS> compilers;
};

} // namespace nc
