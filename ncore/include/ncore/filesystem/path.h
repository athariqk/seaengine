// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: path.h

#pragma once

#include <cstdint>
#include <format>
#include <optional>

#include "../foundation/collection.h"
#include "../foundation/errors.h"

namespace nc::fs {

/**
 * @brief Virtual file system path.
 *
 * Example:
 * @code
 *   data/models/ship.mesh            -> file
 *   data/models/                     -> directory (trailing '/')
 *   data/models/ship.mesh:lod1.tmp   -> file + sub-filename
 *   user/saves/slot1.sav
 * @code
 */
class NCAPI Path {
public:
    constexpr static StringView DATA_PREFIX       = "data/";
    constexpr static StringView USER_PREFIX       = "user/";
    constexpr static const char PATH_DELIMITER    = '/';
    constexpr static const char SUBFILE_DELIMITER = ':';

    enum class Scheme : uint8_t {
        NONE = 0, // invalid / empty
        DATA,     // data/  persisted game data
        USER,     // user/  per-user writable storage
    };

public:
    Path() = default;

    Path( StringView p_str );
    Path( const String& p_str );
    Path( const char* p_str );

    static Error parse( StringView p_str, Path& p_out );

    bool is_valid() const;
    void clear();

    Scheme scheme() const;
    uint64_t get_id() const;

    String string() const;
    StringView string_view() const NC_LIFETIME_BOUND;
    const char* c_str() const NC_LIFETIME_BOUND;

    /**
     * @brief Get path view without the sub-filename.
     */
    StringView get_main() const;
    /**
     * @brief Get path view after "data/" / "user/", without the sub-filename.
     */
    StringView get_relative_path() const;

    /**
     * @brief Get stringified path with the sub-filename flattened into the stem:
     * 'data/parent.file:child.tmp' -> 'data/parent_child.tmp'
     */
    String get_flattened_path() const;
    /**
     * @brief Get stringified relative path with the sub-filename flattened into the stem:
     * 'data/parent.file:child.tmp' -> 'parent_child.tmp'
     */
    String get_flattened_relative_path() const;

    bool is_root() const;
    bool is_directory_path() const;
    bool is_file_path() const;

    StringView get_filename() const;
    /**
     * @brief Return extension without the dot.
     */
    StringView get_extension() const;
    String get_filename_without_extension() const;
    void replace_extension( const char* p_extension ); // "" removes it

    Path get_parent_directory() const;                 // the parent of a root is the root
    Path get_directory_path() const;

    // Appends a relative path to a directory path; '..' can't climb above the root.
    Path join( StringView p_relative ) const;
    Path operator/( StringView p_relative ) const;

    // Appends one file name to a directory path (':' and separators become '_').
    void append_filename( const char* p_filename );

    bool is_under( const Path& p_parent ) const; // same scheme, ancestor or equal
    std::optional<StringView> relative_to( const Path& p_dir ) const;

    bool has_sub_filename() const;
    StringView get_sub_filename() const;
    void set_sub_filename( const char* p_name );
    void clear_sub_filename();
    Path get_path_without_sub_filename() const;

    bool operator==( const Path& p_other ) const;
    bool operator!=( const Path& p_other ) const;

    explicit operator String() const;
    operator StringView() const NC_LIFETIME_BOUND;

private:
    size_t main_end() const; // index of the sub-filename ':' or size()
    size_t name_pos() const; // start of the file name; == main_end() for directories
    size_t ext_dot() const;  // index of the extension '.', or npos
    void rehash();

    static Error append_segments( String& out, StringView rel );
    static bool is_valid_component( StringView s );
    static void append_lower( String& out, StringView s );
    String flatten_path( StringView p_path_view ) const;

private:
    constexpr static size_t NPOS = StringView::npos;
    static_assert( Path::DATA_PREFIX.size() == Path::USER_PREFIX.size() );
    constexpr static size_t ROOT_LEN = Path::DATA_PREFIX.size();

private:
    String _str;
    uint64_t _id   = 0;
    Scheme _scheme = Scheme::NONE;
};

} // namespace nc::fs

namespace std {
template<>
struct hash<nc::fs::Path> {
    size_t operator()( const nc::fs::Path& p ) const noexcept
    {
        return static_cast<size_t>( p.get_id() );
    }
};
} // namespace std

template<>
struct std::formatter<nc::fs::Path, char> : std::formatter<nc::StringView, char> {
    template<typename FormatContext>
    auto format( const nc::fs::Path& p, FormatContext& ctx ) const
    {
        return std::formatter<nc::StringView, char>::format( p.string_view(), ctx );
    }
};
