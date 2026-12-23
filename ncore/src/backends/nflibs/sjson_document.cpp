// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: sjson_document.cpp

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <utility>

#include <ncore/utils/math.h>

extern "C" {
#include <nflibs.h>
}

#include <backends/nflibs/sjson_document.h>

#include <ncore/foundation/memory.h>

namespace nc::backends::nflibs {

namespace {

constexpr int MAX_DEPTH = 256;

void* nflibs_realloc( void* p_user, void* p_ptr, int p_old_size, int p_new_size, const char* p_file, int p_line )
{
    ( void ) p_user;
    ( void ) p_old_size;
    ( void ) p_file;
    ( void ) p_line;

    if (p_new_size <= 0) {
        memfree( p_ptr );
        return nullptr;
    }
    return memrealloc( p_ptr, static_cast<size_t>( p_new_size ) );
}

int parse_line( StringView p_message )
{
    int line = 0;
    for (const char c : p_message) {
        if (c < '0' || c > '9')
            break;
        line = line * 10 + ( c - '0' );
    }
    return line;
}

// ===========================================================================
// nfcd -> Var
// ===========================================================================

bool convert_value( nfcd_ConfigData* p_data, nfcd_loc p_loc, Var& p_out, int p_depth, String& p_error )
{
    if (p_depth > MAX_DEPTH) {
        p_error = "document nesting is too deep";
        return false;
    }

    switch (nfcd_type( p_data, p_loc )) {
        case NFCD_TYPE_NULL:
            p_out = Var();
            return true;
        case NFCD_TYPE_FALSE:
            p_out = Var( false );
            return true;
        case NFCD_TYPE_TRUE:
            p_out = Var( true );
            return true;
        case NFCD_TYPE_NUMBER:
            p_out = Var( nfcd_to_number( p_data, p_loc ) );
            return true;
        case NFCD_TYPE_STRING: {
            const char* text = nfcd_to_string( p_data, p_loc );
            p_out            = Var( text ? StringView( text ) : StringView() );
            return true;
        }
        case NFCD_TYPE_ARRAY: {
            Var array       = Var::array();
            const int count = nfcd_array_size( p_data, p_loc );
            for (int i = 0; i < count; ++i) {
                Var item;
                if (!convert_value( p_data, nfcd_array_item( p_data, p_loc, i ), item, p_depth + 1, p_error ))
                    return false;
                array.push( std::move( item ) );
            }
            p_out = std::move( array );
            return true;
        }
        case NFCD_TYPE_OBJECT: {
            Var object      = Var::object();
            const int count = nfcd_object_size( p_data, p_loc );
            for (int i = 0; i < count; ++i) {
                const char* key = nfcd_object_key( p_data, p_loc, i );
                Var value;
                if (!convert_value( p_data, nfcd_object_value( p_data, p_loc, i ), value, p_depth + 1, p_error ))
                    return false;
                object.set_member( key ? StringView( key ) : StringView(), std::move( value ) );
            }
            p_out = std::move( object );
            return true;
        }
        default:
            p_error = "unsupported value in document";
            return false;
    }
}

// ===========================================================================
// Var -> Simplified JSON
// ===========================================================================

bool is_identifier( StringView p_value )
{
    if (p_value.empty())
        return false;

    const auto is_alpha = []( char c ) { return ( c >= 'A' && c <= 'Z' ) || ( c >= 'a' && c <= 'z' ) || c == '_'; };
    const auto is_alnum = [&]( char c ) { return is_alpha( c ) || ( c >= '0' && c <= '9' ); };

    if (!is_alpha( p_value[0] ))
        return false;
    for (const char c : p_value) {
        if (!is_alnum( c ))
            return false;
    }
    return true;
}

void append_quoted( String& p_out, StringView p_value )
{
    p_out.push_back( '"' );
    for (const unsigned char c : p_value) {
        switch (c) {
            case '"':
                p_out += "\\\"";
                break;
            case '\\':
                p_out += "\\\\";
                break;
            case '\n':
                p_out += "\\n";
                break;
            case '\r':
                p_out += "\\r";
                break;
            case '\t':
                p_out += "\\t";
                break;
            case '\b':
                p_out += "\\b";
                break;
            case '\f':
                p_out += "\\f";
                break;
            default:
                if (c < 0x20) {
                    char buffer[8] = { 0 };
                    std::snprintf( buffer, sizeof( buffer ), "\\u%04x", static_cast<unsigned int>( c ) );
                    p_out.append( buffer, 6 );
                } else {
                    p_out.push_back( static_cast<char>( c ) );
                }
                break;
        }
    }
    p_out.push_back( '"' );
}

void append_number( String& p_out, double p_value, bool p_null_non_finite )
{
    if (!std::isfinite( p_value )) {
        if (p_null_non_finite)
            p_out += "null";
        else
            p_out += "0";
        return;
    }

    char buffer[64];
    // Float-sourced values should print like the original float (0.15 instead
    // of 0.15000000596046448). Prefer the narrower representation when it is
    // an exact round trip.
    const double narrowed = static_cast<double>( static_cast<float>( p_value ) );
    if (math::is_equal_approx( narrowed, p_value )) {
        const auto result = std::to_chars( buffer, buffer + sizeof( buffer ), static_cast<float>( p_value ) );
        p_out.append( buffer, static_cast<size_t>( result.ptr - buffer ) );
    } else {
        const auto result = std::to_chars( buffer, buffer + sizeof( buffer ), p_value );
        p_out.append( buffer, static_cast<size_t>( result.ptr - buffer ) );
    }
}

void write_key( String& p_out, StringView p_key, const WriteOptions& p_options )
{
    if (!p_options.quote_keys && is_identifier( p_key ))
        p_out.append( p_key.data(), p_key.size() );
    else
        append_quoted( p_out, p_key );
}

void append_indent( String& p_out, int p_indent, int p_width )
{
    p_out.append( static_cast<size_t>( std::max( p_indent, 0 ) * std::max( p_width, 0 ) ), ' ' );
}

void write_value( String& p_out, const Var& p_value, const WriteOptions& p_options, int p_indent, bool p_inline );

void write_object( String& p_out, const Var& p_value, const WriteOptions& p_options, int p_indent, bool p_inline )
{
    const size_t count     = p_value.member_count();
    const char* separator  = p_options.equal_sign ? " = " : ": ";
    const bool inline_here = p_inline || !p_options.pretty;

    if (count == 0) {
        p_out += "{}";
        return;
    }

    if (inline_here) {
        p_out += "{ ";
        for (size_t i = 0; i < count; ++i) {
            if (i > 0)
                p_out += ", ";
            write_key( p_out, p_value.member_name( i ), p_options );
            p_out += separator;
            write_value( p_out, *p_value.member_value( i ), p_options, p_indent, true );
        }
        p_out += " }";
        return;
    }

    p_out += "{\n";
    for (size_t i = 0; i < count; ++i) {
        append_indent( p_out, p_indent + 1, p_options.indent_width );
        write_key( p_out, p_value.member_name( i ), p_options );
        p_out += separator;
        write_value( p_out, *p_value.member_value( i ), p_options, p_indent + 1, false );
        p_out.push_back( '\n' );
    }
    append_indent( p_out, p_indent, p_options.indent_width );
    p_out.push_back( '}' );
}

void write_value( String& p_out, const Var& p_value, const WriteOptions& p_options, int p_indent, bool p_inline )
{
    switch (p_value.type()) {
        case Var::Type::NIL:
            p_out += "null";
            break;
        case Var::Type::BOOL:
            p_out += p_value.as_bool() ? "true" : "false";
            break;
        case Var::Type::NUMBER:
            append_number( p_out, p_value.as_number(), p_options.null_non_finite );
            break;
        case Var::Type::STRING:
            append_quoted( p_out, p_value.as_string() );
            break;
        case Var::Type::ARRAY: {
            p_out.push_back( '[' );
            const size_t count = p_value.size();
            for (size_t i = 0; i < count; ++i) {
                if (i > 0)
                    p_out += ", ";
                write_value( p_out, *p_value.at( i ), p_options, p_indent, true );
            }
            p_out.push_back( ']' );
            break;
        }
        case Var::Type::OBJECT:
            write_object( p_out, p_value, p_options, p_indent, p_inline );
            break;
        default:
            p_out += "null";
            break;
    }
}

} // namespace

bool parse_sjson( StringView p_text, Var& p_out, ParseDiagnostics& p_diag )
{
    p_out       = Var();
    p_diag.line = 0;
    p_diag.message.clear();

    const char* begin = p_text.data();
    size_t size       = p_text.size();

    // nflibs works on a NUL-terminated string and does not like the UTF-8 BOM.
    if (size >= 3 && static_cast<unsigned char>( begin[0] ) == 0xEF && static_cast<unsigned char>( begin[1] ) == 0xBB &&
        static_cast<unsigned char>( begin[2] ) == 0xBF) {
        begin += 3;
        size -= 3;
    }

    String text;
    if (size > 0)
        text.assign( begin, size );

    nfcd_ConfigData* data = nfcd_make( nflibs_realloc, nullptr, 0, 0 );
    if (!data) {
        p_diag.message = "unable to allocate document";
        return false;
    }

    nfjp_Settings settings{};
    settings.unquoted_keys        = 1;
    settings.c_comments           = 1;
    settings.implicit_root_object = 1;
    settings.optional_commas      = 1;
    settings.equals_for_colon     = 1;

    const char* parse_error = nfjp_parse_with_settings( text.c_str(), &data, &settings );
    if (parse_error) {
        p_diag.message = String( parse_error );
        p_diag.line    = parse_line( p_diag.message );
        nfcd_free( data );
        return false;
    }

    String convert_error;
    const bool converted = convert_value( data, nfcd_root( data ), p_out, 0, convert_error );
    nfcd_free( data );

    if (!converted) {
        p_out          = Var();
        p_diag.message = std::move( convert_error );
        return false;
    }
    return true;
}

String write_sjson( const Var& p_value, const WriteOptions& p_options )
{
    String out;

    if (!p_value.is_object() || !p_options.pretty || !p_options.implicit_root) {
        write_value( out, p_value, p_options, 0, !p_options.pretty );
        if (p_options.pretty)
            out.push_back( '\n' );
        return out;
    }

    const char* separator = p_options.equal_sign ? " = " : ": ";
    const size_t count    = p_value.member_count();
    for (size_t i = 0; i < count; ++i) {
        if (i > 0)
            out.push_back( '\n' );

        write_key( out, p_value.member_name( i ), p_options );

        const Var& value = *p_value.member_value( i );
        if (value.is_object()) {
            out.push_back( ' ' );
            write_value( out, value, p_options, 0, false );
        } else {
            out += separator;
            write_value( out, value, p_options, 0, false );
        }
        out.push_back( '\n' );
    }
    return out;
}

} // namespace nc::backends::nflibs
