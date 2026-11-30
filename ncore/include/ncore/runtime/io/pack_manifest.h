// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: pack_manifest.h

#pragma once

#include "resource_pack.h"

namespace nc {

/**
 * @brief Mount table built from data/manifest.txt.
 *
 * The manifest is the only source of truth. Missing file, invalid lines,
 * and failed pack opens all abort the mount.
 */
class NCAPI PackManifest {
public:
    /**
     * @brief Parse and mount packs listed at p_filepath.
     *
     * Trims lines, skips blank and # comment lines.
     * Fails hard on invalid names (contains "..", starts with / or \\).
     */
    Error parse( const FileSystemPath& p_filepath );

    /**
     * @brief Look up a mounted pack by filename.
     *
     * Accepts both "foldername" and "foldername.pak".
     */
    Ref<ResourcePack> find_package( StringView p_filename ) const;

    /**
     * @brief Serialize mounted pack filenames into manifest format (one per line).
     */
    String serialize() const;

    void clear();

private:
    StringView trim( StringView sv ) const;
    bool is_comment( StringView sv ) const;
    bool is_valid_name( StringView sv ) const;
    Error open_pack( const FileSystemPath& p_pak_path );

private:
    DynamicArray<Ref<ResourcePack>> packages;
};

} // namespace nc
