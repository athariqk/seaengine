// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_format_binary.h
// The main loader and saver for every resource format.

#pragma once

#include <ncore/collection.h>

#include <ncore/services/resource_loader.h>
#include <ncore/services/resource_saver.h>

namespace nc {

using ResourceBinaryData = Blob;

/**
 * @brief A parsed resource binary data split into its header and its payload bytes.
 */
struct ParsedResourceBinaryData {
    ResourceHeader header;
    const std::byte* payload = nullptr;
    size_t payload_size      = 0;

    /**
     * @brief Validate and split a compiled binary data.
     */
    Error parse( const ResourceBinaryData& p_blob );
};

/**
 * @brief Reads compiled artifacts from the `NCRS` binary container.
 */
class NCAPI ResourceFormatLoaderBinary : public IResourceFormatLoader {
    NCLASS( ResourceFormatLoaderBinary, IResourceFormatLoader )

public:
    Ref<IResource> load( const fs::Path& p_path, ResourceHeader* p_header = nullptr ) override;
    bool is_handling_format( const ResourceTypeId& p_format_id ) const override;
    void get_dependencies( const fs::Path& p_path, DynamicArray<fs::Path>& p_dependencies ) override;
};

/**
 * @brief Writes compiled artifacts in the `NCRS` binary container.
 */
class NCAPI ResourceFormatSaverBinary : public IResourceFormatSaver {
    NCLASS( ResourceFormatSaverBinary, IResourceFormatSaver )

public:
    Error save(
        const Ref<IResource>& p_resource, const fs::Path& p_path, const ResourceHeader* p_meta = nullptr
    ) override;
    bool is_handling_format( const ResourceTypeId& p_format_id ) const override;

    /**
     * @brief Build the `NCRS` artifact bytes for `p_resource` in memory.
     */
    Error serialize_resource(
        const Ref<IResource>& p_resource, const ResourceHeader* p_meta, ResourceBinaryData& p_out
    ) const;
};

} // namespace nc
