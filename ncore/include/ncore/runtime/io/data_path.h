// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: data_path.h

#pragma once

#include <cstdint>
#include <format>

#include <ncore/core/collection.h>
#include <ncore/core/filesystem.h>

namespace nc {

/**
 * @brief Virtual path for persisted data.
 */
class NCAPI DataPath {
public:
    constexpr static StringView PATH_PREFIX       = "data://";
    constexpr static const char PATH_DELIMITER    = '/';
    constexpr static const char SUBFILE_DELIMITER = ':';

public:
    DataPath() = default;

    DataPath( const String& p_str );
    DataPath( StringView p_str );
    DataPath( const char* p_str );

    bool is_valid() const;
    void clear();

    uint64_t get_id() const;

    // Returns the full logical path (includes "data://"), lower-cased.
    // If a sub-filename is present, returns the full form with the sub part.
    const String& string() const NC_LIFETIME_BOUND;

    StringView view() const NC_LIFETIME_BOUND;
    const char* c_str() const NC_LIFETIME_BOUND;

    StringView get_relative_path( int32_t p_depth = 0 ) const;
    FileSystemPath get_native_path( const FileSystemPath& p_data_root ) const;

    bool is_root_path() const;
    bool is_directory_path() const;
    bool is_file_path() const;

    String get_filename() const;
    String get_filename_without_extension() const;
    String get_extension() const;
    void replace_extension( const char* p_extension );

    DataPath get_parent_directory() const;
    DataPath get_directory_path() const;
    void append_filename( const char* p_filename );

    bool has_parent_directory() const;
    int32_t get_directory_depth() const;
    int32_t get_path_depth() const;

    StringView get_directory_at( int32_t p_index ) const;

    bool is_under( const DataPath& p_parent ) const;

    // Sub-filename support (data://parent.ext:child.sub)
    bool has_sub_filename() const;
    StringView get_sub_filename() const;
    void set_sub_filename( const char* p_name );
    void clear_sub_filename();
    DataPath get_path_without_sub_filename() const;

    bool operator==( const DataPath& other ) const;
    bool operator!=( const DataPath& other ) const;

    operator String() const;
    operator StringView() const NC_LIFETIME_BOUND;

protected:
    void from_string( StringView p_path );

private:
    void calculate_id();
    bool validate() const;

    static String to_lower( StringView sv );
    static StringView strip_prefix( StringView sv NC_LIFETIME_BOUND );
    static void normalize_delimiters( String& s );

private:
    String str;      // full "data://..." form, always lower-cased.
    String sub_path; // full form including sub-filename when present.
    uint64_t id = 0;
};

} // namespace nc

namespace std {
template<>
struct hash<nc::DataPath> {
    size_t operator()( const nc::DataPath& dp ) const noexcept
    {
        return static_cast<size_t>( dp.get_id() );
    }
};
} // namespace std

template<>
struct std::formatter<nc::DataPath, char> : std::formatter<nc::StringView, char> {
    template<typename FormatContext>
    auto format( const nc::DataPath& p, FormatContext& ctx ) const
    {
        return std::formatter<nc::StringView, char>::format( p.view(), ctx );
    }
};
