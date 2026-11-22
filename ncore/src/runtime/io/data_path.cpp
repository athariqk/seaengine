// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: data_path.cpp

#include <algorithm>
#include <cctype>

#include <ncore/runtime/io/data_path.h>

namespace nc {

DataPath::DataPath( const String& p_str )
{
    from_string( StringView( p_str ) );
}

DataPath::DataPath( StringView p_str )
{
    from_string( p_str );
}

DataPath::DataPath( const char* p_str )
{
    from_string( p_str ? StringView( p_str ) : StringView() );
}

void DataPath::from_string( StringView p_path )
{
    str.clear();
    sub_path.clear();
    id = 0;

    if (p_path.empty())
        return;

    String cleaned = to_lower( p_path );
    normalize_delimiters( cleaned );

    StringView view = cleaned;
    view            = strip_prefix( view );

    // Locate sub-filename delimiter (':' after the last directory separator in the relative part)
    size_t sub_pos      = String::npos;
    size_t last_slash   = view.rfind( PATH_DELIMITER );
    size_t search_start = ( last_slash == String::npos ) ? 0 : last_slash + 1;

    if (search_start < view.size()) {
        sub_pos = view.find( SUBFILE_DELIMITER, search_start );
    }

    if (sub_pos != String::npos) {
        // main resource path
        String main_rel( view.substr( 0, sub_pos ) );
        String sub_rel( view.substr( sub_pos + 1 ) );

        str = PATH_PREFIX;
        str.append( main_rel.data(), main_rel.size() );

        sub_path = str;
        sub_path.push_back( SUBFILE_DELIMITER );
        sub_path.append( sub_rel.data(), sub_rel.size() );
    } else {
        str = PATH_PREFIX;
        str.append( view.data(), view.size() );
    }

    if (!validate()) {
        str.clear();
        sub_path.clear();
    }

    calculate_id();
}

String DataPath::to_lower( StringView sv )
{
    String out;
    out.reserve( sv.size() );
    for (char c : sv) {
        out.push_back( static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) ) );
    }
    return out;
}

StringView DataPath::strip_prefix( StringView sv )
{
    if (sv.size() >= PATH_PREFIX.size()) {
        bool match = true;
        for (size_t i = 0; i < PATH_PREFIX.size(); ++i) {
            if (std::tolower( static_cast<unsigned char>( sv[i] ) ) !=
                std::tolower( static_cast<unsigned char>( PATH_PREFIX[i] ) )) {
                match = false;
                break;
            }
        }
        if (match)
            return sv.substr( PATH_PREFIX.size() );
    }
    return sv;
}

void DataPath::normalize_delimiters( String& s )
{
    for (char& c : s) {
        if (c == '\\')
            c = PATH_DELIMITER;
    }
}

bool DataPath::validate() const
{
    const String& p = str.empty() ? sub_path : str;
    if (p.empty())
        return false;

    // Must start with the prefix after construction
    if (!p.starts_with( PATH_PREFIX ))
        return false;

    // Reject obviously bad characters that survived normalization
    for (char c : p) {
        if (c == '\0' || c == '\n' || c == '\r' || c == '\t')
            return false;
    }
    return true;
}

void DataPath::calculate_id()
{
    const String& s = has_sub_filename() ? sub_path : str;
    if (s.empty()) {
        id = 0;
        return;
    }
    id = types::detail::fnv1a( s.c_str(), s.size() );
}

bool DataPath::is_valid() const
{
    return !str.empty() && validate();
}

void DataPath::clear()
{
    str.clear();
    sub_path.clear();
    id = 0;
}

uint64_t DataPath::get_id() const
{
    return id;
}

const String& DataPath::string() const
{
    return has_sub_filename() ? sub_path : str;
}

StringView DataPath::view() const
{
    return string();
}
const char* DataPath::c_str() const
{
    return string().c_str();
}

StringView DataPath::get_relative_path( int32_t p_depth ) const
{
    if (p_depth < 0 || !str.starts_with( PATH_PREFIX ))
        return {};

    StringView rel = StringView( str ).substr( PATH_PREFIX.size() );
    size_t start   = 0;

    for (int32_t i = 0; i < p_depth; ++i) {
        size_t slash = rel.find( PATH_DELIMITER, start );
        if (slash == StringView::npos)
            return {}; // fewer directories than requested

        start = slash + 1;
    }
    return rel.substr( start );
}

FileSystemPath DataPath::get_native_path( const FileSystemPath& p_data_root ) const
{
    return p_data_root / get_relative_path();
}

bool DataPath::is_root_path() const
{
    if (!is_valid())
        return false;
    return str == PATH_PREFIX;
}

bool DataPath::is_directory_path() const
{
    if (!is_valid() || has_sub_filename())
        return false;
    return !str.empty() && str.back() == PATH_DELIMITER;
}

bool DataPath::is_file_path() const
{
    return is_valid() && !is_directory_path();
}

String DataPath::get_filename() const
{
    if (!is_valid() || is_directory_path())
        return {};

    // Extension and filename queries operate on the main resource, not sub-filename
    const String& effective = str;

    size_t last_slash = effective.rfind( PATH_DELIMITER );
    size_t start      = ( last_slash == String::npos ) ? PATH_PREFIX.size() : last_slash + 1;

    if (start >= effective.size())
        return {};

    size_t end = effective.size();
    // cut before any sub part if present in this view (shouldn't be for str)
    size_t colon = effective.find( SUBFILE_DELIMITER, start );
    if (colon != String::npos)
        end = colon;

    return effective.substr( start, end - start );
}

String DataPath::get_filename_without_extension() const
{
    String fn = get_filename();
    if (fn.empty())
        return fn;

    size_t dot = fn.rfind( '.' );
    if (dot != String::npos && dot > 0)
        return fn.substr( 0, dot );
    return fn;
}

String DataPath::get_extension() const
{
    if (!is_valid() || is_directory_path())
        return {};

    // Operate on the main filename, not a sub-filename
    const String& effective = str;

    size_t last_slash = effective.rfind( PATH_DELIMITER );
    size_t start      = ( last_slash == String::npos ) ? PATH_PREFIX.size() : last_slash + 1;

    size_t dot = effective.rfind( '.' );
    if (dot == String::npos || dot < start)
        return {};

    return effective.substr( dot + 1 );
}

void DataPath::replace_extension( const char* p_extension )
{
    if (!p_extension || !is_valid() || is_directory_path())
        return;

    String ext = to_lower( StringView( p_extension ) );
    // remove leading dot if present
    if (!ext.empty() && ext.front() == '.')
        ext.erase( ext.begin() );

    // Always operate on the main resource filename
    String& target = str;

    size_t last_slash = target.rfind( PATH_DELIMITER );
    size_t start      = ( last_slash == String::npos ) ? PATH_PREFIX.size() : last_slash + 1;

    size_t dot = target.rfind( '.' );
    if (dot != String::npos && dot >= start) {
        target.erase( dot + 1, target.size() - dot - 1 );
    } else {
        target.push_back( '.' );
    }
    target.append( ext.data(), ext.size() );

    calculate_id();
}

DataPath DataPath::get_parent_directory() const
{
    if (!is_valid())
        return {};

    const String& effective = str; // hierarchy is based on main path
    size_t last             = effective.rfind( PATH_DELIMITER );

    if (last == String::npos || last <= PATH_PREFIX.size())
        return DataPath( PATH_PREFIX ); // root

    // include the trailing slash for directory
    String parent = effective.substr( 0, last + 1 );
    return DataPath( parent );
}

DataPath DataPath::get_directory_path() const
{
    if (is_directory_path())
        return *this;
    return get_parent_directory();
}

void DataPath::append_filename( const char* p_filename )
{
    if (!p_filename || !is_valid() || !is_directory_path())
        return;

    String fn = to_lower( StringView( p_filename ) );
    // sanitize: no delimiters inside the filename being appended
    for (char& c : fn) {
        if (c == PATH_DELIMITER || c == SUBFILE_DELIMITER)
            c = '_';
    }

    String& target = str;
    if (!target.empty() && target.back() != PATH_DELIMITER)
        target.push_back( PATH_DELIMITER );

    target.append( fn.data(), fn.size() );

    // If it was meant to be a directory, caller should have added trailing /
    // We leave it as caller intent.

    calculate_id();
}

bool DataPath::has_parent_directory() const
{
    if (!is_valid())
        return false;

    StringView rel = get_relative_path();
    size_t slash   = rel.find( PATH_DELIMITER );
    return slash != StringView::npos && slash < rel.size() - 1;
}

int32_t DataPath::get_directory_depth() const
{
    if (!is_valid())
        return 0;

    StringView rel = get_relative_path();
    if (rel.empty())
        return 0;

    int32_t depth = 0;
    size_t pos    = 0;
    while (( pos = rel.find( PATH_DELIMITER, pos ) ) != StringView::npos) {
        ++depth;
        ++pos;
    }
    return depth;
}

int32_t DataPath::get_path_depth() const
{
    int32_t d = get_directory_depth();
    if (is_file_path())
        ++d;
    return d;
}

StringView DataPath::get_directory_at( int32_t p_index ) const
{
    StringView rest = get_relative_path( p_index );
    size_t slash    = rest.find( PATH_DELIMITER );

    if (slash == StringView::npos)
        return {};

    return rest.substr( 0, slash );
}

bool DataPath::is_under( const DataPath& p_parent ) const
{
    if (!is_valid() || !p_parent.is_valid())
        return false;

    StringView self_rel   = get_relative_path();
    StringView parent_rel = p_parent.get_relative_path();

    if (self_rel.size() < parent_rel.size())
        return false;

    // case-insensitive compare is already guaranteed because everything is lower
    return self_rel.substr( 0, parent_rel.size() ) == parent_rel &&
           ( self_rel.size() == parent_rel.size() || self_rel[parent_rel.size()] == PATH_DELIMITER );
}

bool DataPath::has_sub_filename() const
{
    return !sub_path.empty();
}

StringView DataPath::get_sub_filename() const
{
    if (!has_sub_filename())
        return {};

    size_t colon = sub_path.find( SUBFILE_DELIMITER );
    if (colon == String::npos)
        return {};

    return StringView( sub_path ).substr( colon + 1 );
}

void DataPath::set_sub_filename( const char* p_name )
{
    if (!p_name || !is_valid() || !is_file_path())
        return;

    String name = to_lower( StringView( p_name ) );
    // sub-filename should be a single simple name (no path delimiters)
    for (char& c : name) {
        if (c == PATH_DELIMITER || c == SUBFILE_DELIMITER)
            return; // invalid for now
    }

    // Build sub path from current main path
    sub_path = str;
    sub_path.push_back( SUBFILE_DELIMITER );
    sub_path.append( name.data(), name.size() );

    calculate_id();
}

void DataPath::clear_sub_filename()
{
    if (!has_sub_filename())
        return;

    sub_path.clear();
    calculate_id();
}

DataPath DataPath::get_path_without_sub_filename() const
{
    if (!has_sub_filename())
        return *this;
    return DataPath( str );
}

bool DataPath::operator==( const DataPath& other ) const
{
    return id == other.id;
}
bool DataPath::operator!=( const DataPath& other ) const
{
    return id != other.id;
}

DataPath::operator String() const
{
    return string();
}
DataPath::operator StringView() const
{
    return view();
}

} // namespace nc
