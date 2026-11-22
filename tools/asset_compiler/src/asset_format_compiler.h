// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: asset_format_compiler.h

#pragma once

#include <filesystem>
#include <functional>

#include <ncore/core/errors.h>
#include <ncore/object/object_info.h>
#include <ncore/runtime/io/resource.h>

namespace nc {

class IResource;

struct AssetImportContext {
    FileSystemPath root_path;
    std::function<RID( const String& filepath )> load;
    std::function<Ref<IResource>( RID handle )> get;
    bool skip_cache;
};

/***
 * @brief Base class for asset compilers.
 */
class IAssetFormatCompiler : public RefCounted {
    NCLASS( IAssetFormatCompiler, RefCounted )

public:
    virtual StringView get_format_name() const                 = 0;
    virtual bool is_handling_extension( StringView ext ) const = 0;

    virtual Error compile( const FileSystemPath& p_input, Ref<IResource>& p_out, AssetImportContext p_ctx ) = 0;
};

} // namespace nc
