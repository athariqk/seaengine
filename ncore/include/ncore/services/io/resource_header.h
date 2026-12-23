// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_header.h

#pragma once

#include "resource.h"

namespace nc {

/**
 * @brief Describes the contents of a resource, every resource has a header
 */
struct NCAPI ResourceHeader {
    static constexpr char MAGIC[4]            = { 'N', 'C', 'R', 'S' };
    static constexpr uint32_t CURRENT_VERSION = 1;

    ResourceHeader() = default;

    ResourceHeader( int32_t p_version, ResourceTypeId p_type, uint64_t p_source_hash ) :
        version( p_version ),
        type_id( p_type ),
        source_hash( p_source_hash )
    {}

    void clear()
    {
        *this = ResourceHeader();
    }

    ResourceTypeId get_type_id() const
    {
        return type_id;
    }

    void add_install_dependency( const fs::Path& p_dep_path )
    {
        install_dependencies.push_back( p_dep_path );
    }

    NC_PROPERTY() uint32_t version = 0;
    NC_PROPERTY() ResourceTypeId type_id;
    NC_PROPERTY() DynamicArray<fs::Path> install_dependencies;
    NC_PROPERTY() uint64_t source_hash = 0;
};

} // namespace nc
