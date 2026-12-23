// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: ncore_tools/resources/bundler.h
// TODO: OVERHAUL

#pragma once

#include <filesystem>

#include <ncore/foundation/collection.h>
#include <ncore/foundation/errors.h>
#include <ncore/services/io/resource.h>
#include <ncore_tools/export.h>

namespace nc::tools {

/**
 * @brief ResourceBundler represents a .pak file.
 *
 * Responsible for IO operations relating to it.
 */
class NCTOOLS_API ResourceBundler : public RefCounted {
    NCLASS( ResourceBundler, RefCounted )

public:
    ResourceBundler();
    ~ResourceBundler() override;

    Error open( const std::filesystem::path& p_pak_path, bool p_writable = false );
    static Error open( const std::filesystem::path& p_pak_path, Ref<ResourceBundler>& p_out, bool p_writable = false );

    Error save( StringView p_entry_name, const Ref<IResource>& p_in, const ResourceBuildInfo& p_info = {} );
    Error load( StringView p_entry_name, Ref<IResource>& p_out, ResourceHeader* p_header = nullptr ) const;

    /**
     * @brief Read an entry's raw bytes without deserializing.
     */
    Error read( StringView p_entry_name, Blob& p_out ) const;

    bool has_entry( StringView p_entry_name ) const;
    DynamicArray<String> get_entries( StringView p_prefix = {} ) const;

    StringView get_filename() const NC_LIFETIME_BOUND;

    /**
     * @brief Flush pending writes to disk (for writable packs).
     */
    Error flush();

private:
    void sync_entries();

    std::filesystem::path path;
    String filename;
    bool writable = false;
    DynamicArray<String> entries;

    struct Impl;
    Ptr<Impl> pImpl;
};

} // namespace nc::tools
