// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: path.cpp

#include <ncore/filesystem/path.h>
#include <ncore/types/types.h>

namespace nc::fs {

Path::Path( StringView p_str )
{
    parse( p_str, *this );
}

Path::Path( const String& p_str ) : Path( StringView( p_str ) ) {}

Path::Path( const char* p_str ) : Path( p_str ? StringView( p_str ) : StringView() ) {}

Error Path::parse( StringView p_str, Path& p_out )
{
    p_out.clear();

    if (p_str.empty())
        return Error::ERR_INVALID_PARAMETER;

    const bool is_data = p_str.starts_with( DATA_PREFIX );
    if (!is_data && !p_str.starts_with( USER_PREFIX ))
        return Error::ERR_INVALID_PARAMETER;

    String str;
    str.append( is_data ? DATA_PREFIX.data() : USER_PREFIX.data(), ROOT_LEN );
    StringView rel = p_str.substr( ROOT_LEN );

    StringView sub;
    const size_t colon = rel.find( SUBFILE_DELIMITER );
    if (colon != NPOS) {
        sub = rel.substr( colon + 1 );
        rel = rel.substr( 0, colon );
    }

    if (auto err = append_segments( str, rel ); NC_FAILED( err ))
        return err;

    if (colon != NPOS) {
        // sub-filename is only legal on a file path
        if (str.back() == PATH_DELIMITER || sub.empty() || !is_valid_component( sub ))
            return Error::ERR_INVALID_PARAMETER;
        str.push_back( SUBFILE_DELIMITER );
        append_lower( str, sub );
    }

    p_out._str    = std::move( str );
    p_out._scheme = is_data ? Scheme::DATA : Scheme::USER;
    p_out.rehash();

    return Error::OK;
}

bool Path::is_valid() const
{
    if (_scheme == Scheme::NONE)
        return false;

    if (_str.size() < ROOT_LEN)
        return false;

    const StringView expected = ( _scheme == Scheme::DATA ) ? DATA_PREFIX : USER_PREFIX;
    return _str.starts_with( expected );
}

void Path::clear()
{
    *this = Path();
}

Path::Scheme Path::scheme() const
{
    return _scheme;
}

uint64_t Path::get_id() const
{
    return _id;
}

String Path::string() const
{
    return _str;
}

StringView Path::string_view() const
{
    return _str;
}

const char* Path::c_str() const
{
    return _str.c_str();
}

//-------------------------------------------------------------------------

size_t Path::main_end() const
{
    const size_t colon = _str.find( SUBFILE_DELIMITER, ROOT_LEN );
    return colon == String::npos ? _str.size() : colon;
}

size_t Path::name_pos() const
{
    if (_str.empty())
        return 0;
    const size_t end = main_end();
    return _str[end - 1] == PATH_DELIMITER ? end : _str.rfind( PATH_DELIMITER, end - 1 ) + 1;
}

size_t Path::ext_dot() const
{
    const size_t start = name_pos();
    const size_t dot   = StringView( _str ).substr( start, main_end() - start ).rfind( '.' );
    return ( dot == NPOS || dot == 0 ) ? NPOS : start + dot; // ".hidden" has no extension
}

void Path::rehash()
{
    _id = types::detail::fnv1a( _str.c_str(), _str.size() );
}

Error Path::append_segments( String& out, StringView rel )
{
    const size_t last     = rel.find_last_of( "/\\" );
    const StringView tail = rel.substr( last == NPOS ? 0 : last + 1 );
    const bool is_dir     = tail.empty() || tail == "." || tail == "..";

    for (size_t i = 0; i < rel.size();) {
        size_t j = rel.find_first_of( "/\\", i );
        if (j == NPOS)
            j = rel.size();
        const StringView seg = rel.substr( i, j - i );
        i                    = j + 1;

        if (seg.empty() || seg == ".")
            continue;

        if (seg == "..") {
            if (out.size() <= ROOT_LEN)
                return Error::ERR_INVALID_PARAMETER; // '..' escapes the root
            out.pop_back();
            out.erase( out.rfind( '/' ) + 1 );
            continue;
        }

        if (!is_valid_component( seg ))
            return Error::ERR_INVALID_PARAMETER; // invalid character
        append_lower( out, seg );
        out.push_back( '/' );
    }

    if (!is_dir)
        out.pop_back(); // the last segment was a file name

    return Error::OK;
}

inline bool is_sep( char c )
{
    return c == '/' || c == '\\';
}
inline char lower_ascii( char c )
{
    return ( c >= 'A' && c <= 'Z' ) ? char( c + 32 ) : c;
}

bool Path::is_valid_component( StringView s )
{
    for (char c : s) {
        if (is_sep( c ) || c == ':' || static_cast<unsigned char>( c ) < 0x20 || c == 0x7F)
            return false;
    }
    return true;
}

void Path::append_lower( String& out, StringView s )
{
    for (char c : s)
        out.push_back( lower_ascii( c ) );
}

String Path::flatten_path( StringView p_path_view ) const
{
    if (!has_sub_filename())
        return String( p_path_view.data(), p_path_view.size() );

    if (const size_t dot = ext_dot(); dot != NPOS)
        p_path_view = p_path_view.substr( 0, dot - ROOT_LEN ); // drop the main file's extension

    const StringView sub = get_sub_filename();
    String out( p_path_view.data(), p_path_view.size() );
    out.push_back( '_' );
    out.append( sub.data(), sub.size() );
    return out;
}

//-------------------------------------------------------------------------

StringView Path::get_main() const
{
    return StringView( _str ).substr( 0, main_end() );
}

StringView Path::get_relative_path() const
{
    return is_valid() ? get_main().substr( ROOT_LEN ) : StringView();
}

String Path::get_flattened_path() const
{
    return flatten_path( string_view() );
}

String Path::get_flattened_relative_path() const
{
    StringView rel = get_relative_path();
    return flatten_path( rel );
}

bool Path::is_root() const
{
    return is_valid() && _str.size() == DATA_PREFIX.size();
}

bool Path::is_directory_path() const
{
    return is_valid() && _str.back() == PATH_DELIMITER;
}

bool Path::is_file_path() const
{
    return is_valid() && !is_directory_path();
}

//-------------------------------------------------------------------------

StringView Path::get_filename() const
{
    return get_main().substr( name_pos() );
}

StringView Path::get_extension() const
{
    const size_t dot = ext_dot();
    return dot == NPOS ? StringView() : get_main().substr( dot + 1 );
}

String Path::get_filename_without_extension() const
{
    StringView name = get_filename();
    if (const size_t dot = ext_dot(); dot != NPOS)
        name = name.substr( 0, dot - name_pos() );
    return String( name.data(), name.size() );
}

void Path::replace_extension( const char* p_extension )
{
    NC_FAIL_MSG_RET( p_extension && is_file_path(), "needs a file path and an extension" );

    StringView ext( p_extension );
    if (!ext.empty() && ext.front() == '.')
        ext.remove_prefix( 1 );
    NC_FAIL_MSG_RET( is_valid_component( ext ), "invalid extension" );

    const size_t dot = ext_dot();
    const size_t end = main_end();

    String out( _str.data(), dot != NPOS ? dot : end );
    if (!ext.empty()) {
        out.push_back( '.' );
        append_lower( out, ext );
    }
    out.append( _str.data() + end, _str.size() - end ); // keeps ":sub" if present

    _str = std::move( out );
    rehash();
}

//-------------------------------------------------------------------------

Path Path::get_parent_directory() const
{
    if (!is_valid() || is_root())
        return *this;

    StringView main = get_main();
    if (main.back() == PATH_DELIMITER)
        main.remove_suffix( 1 ); // directory: skip its own trailing '/'

    Path p;
    p._str    = String( main.data(), main.rfind( PATH_DELIMITER ) + 1 );
    p._scheme = _scheme;
    p.rehash();
    return p;
}

Path Path::get_directory_path() const
{
    return is_directory_path() ? *this : get_parent_directory();
}

Path Path::join( StringView p_relative ) const
{
    Path p = *this;
    NC_FAIL_MSG_RETVAL( is_directory_path(), p, "base must be a directory path" );

    if (auto err = append_segments( p._str, p_relative ); NC_FAILED( err )) {
        p.clear(); // result is invalid
        return p;
    }

    p.rehash();
    return p;
}

Path Path::operator/( StringView p_relative ) const
{
    return join( p_relative );
}

void Path::append_filename( const char* p_filename )
{
    NC_FAIL_MSG_RET( p_filename && p_filename[0] != '\0', "empty file name" );

    String name( p_filename );
    for (char& c : name) {
        if (is_sep( c ) || c == SUBFILE_DELIMITER)
            c = '_';
    }
    NC_FAIL_MSG_RET( name != "." && name != "..", "'.' and '..' are not file names" );

    *this = join( StringView( name ) );
}

bool Path::is_under( const Path& p_parent ) const
{
    if (!is_valid() || _scheme != p_parent._scheme)
        return false;

    const StringView self = get_main();
    const StringView par  = p_parent.get_main();

    return self.substr( 0, par.size() ) == par &&
           ( self.size() == par.size() || par.back() == PATH_DELIMITER || self[par.size()] == PATH_DELIMITER );
}

std::optional<StringView> Path::relative_to( const Path& p_dir ) const
{
    if (!is_under( p_dir ))
        return std::nullopt;

    const StringView self = get_main();
    size_t n              = p_dir.get_main().size();
    if (n < self.size() && self[n] == PATH_DELIMITER)
        ++n; // skip the separator between dir and the remainder
    return self.substr( n );
}

//-------------------------------------------------------------------------

bool Path::has_sub_filename() const
{
    return main_end() != _str.size();
}

StringView Path::get_sub_filename() const
{
    return StringView( _str ).substr( main_end() + ( has_sub_filename() ? 1 : 0 ) );
}

void Path::set_sub_filename( const char* p_name )
{
    NC_FAIL_MSG_RET( p_name && is_file_path(), "needs a file path" );

    const StringView name( p_name );
    NC_FAIL_MSG_RET( !name.empty() && is_valid_component( name ), "invalid sub-filename" );

    _str.resize( main_end() ); // drops the previous sub-filename, if any
    _str.push_back( SUBFILE_DELIMITER );
    append_lower( _str, name );
    rehash();
}

void Path::clear_sub_filename()
{
    if (!has_sub_filename())
        return;
    _str.resize( main_end() );
    rehash();
}

Path Path::get_path_without_sub_filename() const
{
    Path p = *this;
    p.clear_sub_filename();
    return p;
}

bool Path::operator==( const Path& p_other ) const
{
    return _id == p_other._id && _str == p_other._str;
}

bool Path::operator!=( const Path& p_other ) const
{
    return !( *this == p_other );
}

Path::operator String() const
{
    return _str;
}

Path::operator StringView() const NC_LIFETIME_BOUND
{
    return _str;
}

} // namespace nc::fs
