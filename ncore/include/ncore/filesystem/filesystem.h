// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: filesystem.h

#pragma once

#include "file.h"
#include "path.h"

namespace nc {

/**
 * @brief Process-wide virtual filesystem.
 */
class NCAPI FileSystem {
public:
    /**
     * @brief Metadata for one filesystem entry.
     */
    struct Stat {
        fs::File::Type type = fs::File::Type::OTHER;
        uint64_t size       = 0;
        int64_t mod_time    = 0;
    };

public:
    static FileSystem* get();

    FileSystem( const FileSystem& )            = delete;
    FileSystem& operator=( const FileSystem& ) = delete;

    /**
     * @brief Initialize the filesystem.
     * @param p_data_dir The absolute platform-dependent path to a read-only data directory.
     * @param p_user_dir The absolute platform-dependent path to a writable user directory.
     */
    Error init( const char* p_argv0, const char* p_data_dir, const char* p_user_dir );
    void shutdown();
    bool is_initialized() const;

    /**
     * @brief Mount a physical directory or archive at an optional mount point.
     *
     * @param p_prepend True to search this mount before already-mounted ones.
     */
    Error mount( const String& p_dir, StringView p_mount_point = {}, bool p_prepend = false );
    Error unmount( const String& p_dir );
    Error unmount_all();

    bool exists( const fs::Path& p_path ) const;
    bool is_directory( const fs::Path& p_path ) const;
    Error stat( const fs::Path& p_path, Stat* p_out ) const;

    String globalize_path( const fs::Path& p_path ) const;

    /**
     * @brief Entry names directly under a directory path.
     */
    DynamicArray<String> enumerate( const fs::Path& p_dir_path ) const;

    /**
     * @brief Read a whole entry into memory.
     */
    Error read( const fs::Path& p_path, Blob& p_out ) const;

    /**
     * @brief Write a whole entry, truncating it and creating missing parents.
     *
     * Only the `user/` scheme is writable; `data/` is a read-only mount.
     */
    Error write( const fs::Path& p_path, BlobView p_data ) const;

    /**
     * @brief Open a file. Write modes require a 'user/' path.
     *
     * This creates missing parent directories.
     */
    Ref<fs::File> open( const fs::Path& p_path, fs::File::Mode p_mode = fs::File::Mode::READ ) const;

    /**
     * @brief Human-readable description of the last error.
     */
    String get_last_error() const;

private:
    FileSystem() = default;

    DynamicArray<String> get_search_paths() const;

private:
    bool _initialized = false;
};

} // namespace nc
