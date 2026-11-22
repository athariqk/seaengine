// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_pack.h

#pragma once

#include <ncore/core/collection.h>
#include <ncore/core/errors.h>

#include "resource.h"

namespace nc {

/**
 * @brief On-disk header of a compiled resource file.
 */
struct NCAPI ResourceHeader {
    NC_PROPERTY() ResourceFormatId format_id;
    NC_PROPERTY() uint32_t version    = 0;
    NC_PROPERTY() uint64_t size_bytes = 0;
};

/**
 * @brief ResourcePack represents a .pak file.
 *
 * Responsible for IO operations relating to it.
 */
class NCAPI ResourcePack : public RefCounted {
    NCLASS( ResourcePack, RefCounted )

public:
    ResourcePack();
    ~ResourcePack() override;

    Error open( const FileSystemPath& p_pak_path, bool p_writable = false );
    static Error open( const FileSystemPath& p_pak_path, Ref<ResourcePack>& p_out, bool p_writable = false );

    Error save( StringView p_entry_name, const Ref<IResource>& p_in );
    Error load( StringView p_entry_name, Ref<IResource>& p_out ) const;

    bool has_entry( StringView p_entry_name ) const;
    DynamicArray<String> get_entries( StringView p_prefix = {} ) const;

    StringView get_filename() const NC_LIFETIME_BOUND;

    /**
     * @brief Flush pending writes to disk (for writable packs).
     */
    Error flush();

private:
    void sync_entries();

    FileSystemPath path;
    String filename;
    bool writable = false;
    DynamicArray<String> entries;

    struct Impl;
    Ptr<Impl> pImpl;
};

} // namespace nc
