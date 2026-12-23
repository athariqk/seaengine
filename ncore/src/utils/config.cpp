// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: config.cpp

#include <algorithm>
#include <charconv>
#include <cstdint>

#include <ncore/filesystem/filesystem.h>
#include <ncore/types/variant_bind.h>
#include <ncore/types/variant_parser.h>
#include <ncore/utils/config.h>
#include <ncore/utils/log.h>

namespace nc {

namespace {

using Type = Var::Type;

void warn_wrong_type( StringView p_p_key, StringView p_expected, Type p_actual )
{
    if (p_actual == Type::NIL)
        return;
    NC_LOG_WARN_C( log::IO, "Config p_key '{}' expects {}, got {}.", p_p_key, p_expected, Var::type_name( p_actual ) );
}

// Reads up to p_max_count leading numbers from p_array. A non-number element stops the read.
int read_array_floats( const Var& p_array, float* p_out, int p_max_count )
{
    const size_t count = std::min( p_array.size(), static_cast<size_t>( p_max_count ) );
    for (size_t i = 0; i < count; ++i) {
        const Var* item = p_array.at( i );
        if (!item || !item->is_number())
            return static_cast<int>( i );
        p_out[i] = static_cast<float>( item->as_number() );
    }
    return static_cast<int>( count );
}

} // namespace

ConfigFile::ConfigFile() = default;

ConfigFile::ConfigFile( const fs::Path& p_path ) : ConfigFile()
{
    load( p_path );
}

ConfigFile::~ConfigFile() = default;

Error ConfigFile::operator()( const fs::Path& p_path )
{
    return load( p_path );
}

bool ConfigFile::has_error() const
{
    return !_error_msg.empty();
}

String ConfigFile::operator[]( StringView p_p_key ) const
{
    return get( p_p_key );
}

bool ConfigFile::has( StringView p_key ) const
{
    const Var* node = _root.find( p_key );
    return node && !node->is_nil();
}

Error ConfigFile::load( const fs::Path& p_path )
{
    _file_path  = p_path;
    _load_error = Error::OK;
    _error_msg.clear();

    Blob bytes;
    if (Error read_error = FileSystem::get()->read( p_path, bytes ); NC_FAILED( read_error )) {
        _error_msg  = get_error_string( read_error );
        _load_error = read_error;
        return _load_error;
    }

    String text;
    if (!bytes.empty())
        text.assign( reinterpret_cast<const char*>( bytes.data() ), bytes.size() );

    ParseDiagnostics diagnostics;
    if (!parse_var( text, _root, &diagnostics )) {
        _error_msg = diagnostics.message;
        if (diagnostics.line > 0) {
            String located;
            // located += "line ";

            char buffer[16];
            const auto result = std::to_chars( buffer, buffer + sizeof( buffer ), diagnostics.line );
            located.append( buffer, static_cast<size_t>( result.ptr - buffer ) );

            // located += ": ";
            located += diagnostics.message;
            _error_msg = std::move( located );
        }

        _load_error = Error::ERR_FILE_CORRUPT;
        return _load_error;
    }

    if (!_root.is_object()) {
        NC_LOG_WARN_C( log::IO, "Config file '{}' has a non-object root, saving will replace it.", p_path );
    }

    return Error::OK;
}

Error ConfigFile::get_load_error() const
{
    return _load_error;
}

const String& ConfigFile::get_error_message() const
{
    return _error_msg;
}

Error ConfigFile::save()
{
    return save( _file_path );
}

Error ConfigFile::save( const fs::Path& p_path )
{
    if (NC_FAILED( _load_error )) {
        return Error::ERR_NOT_CONFIGURED;
    }

    String text = write_var( _root );
    const BlobView data( reinterpret_cast<std::byte*>( text.data() ), text.size() );
    if (Error write_error = FileSystem::get()->write( p_path, data ); NC_FAILED( write_error )) {
        return write_error;
    }

    _file_path = p_path;
    return Error::OK;
}

String ConfigFile::get( StringView p_key, const String& p_default_value ) const
{
    const Var* node = _root.find( p_key );
    if (!node || !node->is_string()) {
        warn_wrong_type( p_key, "string", node ? node->type() : Type::NIL );
        return p_default_value;
    }
    return String( node->as_string() );
}

String ConfigFile::get_string( StringView p_key, const String& p_default_value ) const
{
    return get( p_key, p_default_value );
}

float ConfigFile::get_float( StringView p_key, float p_default_value ) const
{
    const Var* node = _root.find( p_key );
    if (!node || !node->is_number()) {
        warn_wrong_type( p_key, "float", node ? node->type() : Type::NIL );
        return p_default_value;
    }
    return static_cast<float>( node->as_number() );
}

int ConfigFile::get_int( StringView p_key, int p_default_value ) const
{
    const Var* node = _root.find( p_key );
    if (!node || !node->is_number()) {
        warn_wrong_type( p_key, "int", node ? node->type() : Type::NIL );
        return p_default_value;
    }
    return static_cast<int>( node->as_number() );
}

bool ConfigFile::get_bool( StringView p_key, bool p_default_value ) const
{
    const Var* node = _root.find( p_key );
    if (!node || !node->is_bool()) {
        warn_wrong_type( p_key, "bool", node ? node->type() : Type::NIL );
        return p_default_value;
    }
    return node->as_bool();
}

Vec3f ConfigFile::get_vec3( StringView p_key, Vec3f p_default_value ) const
{
    const Var* node = _root.find( p_key );
    if (!node || !node->is_array()) {
        warn_wrong_type( p_key, "array", node ? node->type() : Type::NIL );
        return p_default_value;
    }

    float out[3] = { p_default_value.x, p_default_value.y, p_default_value.z };
    if (read_array_floats( *node, out, 3 ) < 3) {
        NC_LOG_WARN_C( log::IO, "Config p_key '{}' expects at least 3 numbers.", p_key );
        return p_default_value;
    }
    return Vec3f( out[0], out[1], out[2] );
}

Color ConfigFile::get_color( StringView p_key, Color p_default_value ) const
{
    const Var* node = _root.find( p_key );
    if (!node || !node->is_array()) {
        warn_wrong_type( p_key, "array", node ? node->type() : Type::NIL );
        return p_default_value;
    }

    float rgba[4] = { 0, 0, 0, 255 };
    if (read_array_floats( *node, rgba, 4 ) < 3) {
        NC_LOG_WARN_C( log::IO, "Config p_key '{}' expects 3 or 4 numbers.", p_key );
        return p_default_value;
    }
    return Color(
        static_cast<uint8_t>( rgba[0] ), static_cast<uint8_t>( rgba[1] ), static_cast<uint8_t>( rgba[2] ),
        static_cast<uint8_t>( rgba[3] )
    );
}

void ConfigFile::set( StringView p_key, StringView p_value )
{
    _root.set( p_key, Var( p_value ) );
}

void ConfigFile::set_string( StringView p_key, StringView p_value )
{
    _root.set( p_key, Var( p_value ) );
}

void ConfigFile::set_float( StringView p_key, float p_value )
{
    _root.set( p_key, Var( static_cast<double>( p_value ) ) );
}

void ConfigFile::set_double( StringView p_key, double p_value )
{
    _root.set( p_key, Var( p_value ) );
}

void ConfigFile::set_int( StringView p_key, int p_value )
{
    _root.set( p_key, Var( static_cast<double>( p_value ) ) );
}

void ConfigFile::set_bool( StringView p_key, bool p_value )
{
    _root.set( p_key, Var( p_value ) );
}

void ConfigFile::set_vec3( StringView p_key, Vec3f p_value )
{
    Var array = Var::array();
    array.push( Var( static_cast<double>( p_value.x ) ) );
    array.push( Var( static_cast<double>( p_value.y ) ) );
    array.push( Var( static_cast<double>( p_value.z ) ) );
    _root.set( p_key, std::move( array ) );
}

void ConfigFile::set_color( StringView p_key, Color p_value )
{
    Var array = Var::array();
    array.push( Var( static_cast<double>( p_value.r ) ) );
    array.push( Var( static_cast<double>( p_value.g ) ) );
    array.push( Var( static_cast<double>( p_value.b ) ) );
    array.push( Var( static_cast<double>( p_value.a ) ) );
    _root.set( p_key, std::move( array ) );
}

bool ConfigFile::read_into( TypedPtr p_data ) const
{
    if (NC_FAILED( _load_error )) {
        return false;
    }
    types::BindDiagnostics diagnostics;
    if (!types::read_record( _root, p_data, {}, &diagnostics ))
        return false;
    return true;
}

bool ConfigFile::write_into( ConstTypedPtr p_data )
{
    if (NC_FAILED( _load_error )) {
        return false;
    }
    types::BindDiagnostics diagnostics;
    if (!types::write_record( _root, p_data, &diagnostics ))
        return false;
    return true;
}

} // namespace nc
