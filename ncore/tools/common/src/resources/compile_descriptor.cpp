// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: ncore_tools/resources/compile_descriptor.cpp

#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>

#include <ncore/types/variant_parser.h>
#include <ncore_tools/resources/compile_descriptor.h>

namespace nc::tools {

namespace {

constexpr uint32_t MAX_VERSION = 0xFFFFFFFFu;

bool is_reserved_member( StringView p_name )
{
    return p_name == "type" || p_name == "version" || p_name == "compile_dependencies" ||
           p_name == "install_dependencies" || p_name == "options";
}

String to_string( std::string p_value )
{
    return String( p_value.c_str() );
}

} // namespace

ResourceCompileDescriptor::ResourceCompileDescriptor()
{
    reset();
}

void ResourceCompileDescriptor::reset()
{
    _resource_name.clear();
    _version.reset();
    _compile_dependencies.clear();
    _install_dependencies.clear();
    _options = Var::object();
    _error_message.clear();
}

Error ResourceCompileDescriptor::fail( Error p_error, String p_message )
{
    _error_message = std::move( p_message );
    return p_error;
}

Error ResourceCompileDescriptor::load( const PlatformPath& p_source_file )
{
    reset();

    PlatformPath sidecar = p_source_file;
    sidecar += ".descriptor";

    std::error_code ec;
    if (!std::filesystem::is_regular_file( sidecar, ec ))
        return fail( Error::ERR_FILE_NOT_FOUND, "descriptor file not found" );

    std::ifstream in( sidecar, std::ios::binary );
    if (!in.is_open())
        return fail(
            Error::ERR_FILE_CANT_OPEN, "could not open descriptor file '" + to_string( sidecar.string() ) + "'"
        );

    const std::string text( ( std::istreambuf_iterator<char>( in ) ), std::istreambuf_iterator<char>() );
    if (in.bad())
        return fail(
            Error::ERR_FILE_CANT_READ, "could not read descriptor file '" + to_string( sidecar.string() ) + "'"
        );

    Var parsed;
    ParseDiagnostics diagnostics;
    if (!parse_var( text, parsed, &diagnostics )) {
        String message = "malformed descriptor file '" + to_string( sidecar.string() ) + "'";
        if (!diagnostics.message.empty()) {
            if (diagnostics.line > 0)
                message += std::format( " at line {}: ", diagnostics.line ).c_str();
            else
                message += ": ";
            message += diagnostics.message;
        }
        return fail( Error::ERR_FILE_CORRUPT, std::move( message ) );
    }

    if (!parsed.is_object())
        return fail( Error::ERR_FILE_CORRUPT, "descriptor file root must be an object" );

    String resource_name;
    if (const Var* value = parsed.member( "type" )) {
        if (!value->is_string())
            return fail( Error::ERR_INVALID_PARAMETER, "descriptor field 'type' must be a string" );
        resource_name = String( value->as_string() );
    }

    std::optional<uint32_t> version;
    if (const Var* value = parsed.member( "version" )) {
        if (!value->is_number()) {
            return fail( Error::ERR_INVALID_PARAMETER, "descriptor field 'version' must be a number" );
        }
        const double number = value->as_number();
        if (number < 1.0 || number > static_cast<double>( MAX_VERSION ) || std::floor( number ) != number) {
            return fail( Error::ERR_INVALID_PARAMETER, "descriptor field 'version' must be a positive 32-bit integer" );
        }
        version = static_cast<uint32_t>( number );
    }

    DynamicArray<String> compile_dependencies;
    DynamicArray<String> install_dependency_strings;

    auto read_string_array = [&]( const char* p_name, DynamicArray<String>& p_out ) -> Error {
        const Var* value = parsed.member( p_name );
        if (!value)
            return Error::OK;
        if (!value->is_array())
            return fail( Error::ERR_INVALID_PARAMETER, to_string( std::string( p_name ) + " must be an array" ) );

        for (size_t i = 0; i < value->size(); ++i) {
            const Var* item = value->at( i );
            if (!item || !item->is_string()) {
                return fail(
                    Error::ERR_INVALID_PARAMETER,
                    to_string( std::string( p_name ) + "[" + std::to_string( i ) + "] must be a string" )
                );
            }
            String entry( item->as_string() );
            if (!entry.empty())
                p_out.push_back( std::move( entry ) );
        }
        return Error::OK;
    };

    if (Error err = read_string_array( "compile_dependencies", compile_dependencies ); NC_FAILED( err ))
        return err;
    if (Error err = read_string_array( "install_dependencies", install_dependency_strings ); NC_FAILED( err ))
        return err;

    DynamicArray<fs::Path> install_dependencies;
    install_dependencies.reserve( install_dependency_strings.size() );
    for (const String& entry : install_dependency_strings) {
        fs::Path path( entry );
        if (!path.is_valid()) {
            return fail(
                Error::ERR_INVALID_PARAMETER,
                "descriptor field install_dependency '" + entry + "' is not a valid `data/` path"
            );
        }
        install_dependencies.push_back( std::move( path ) );
    }

    Var merged                  = Var::object();
    const Var* explicit_options = parsed.member( "options" );
    if (explicit_options) {
        if (!explicit_options->is_object())
            return fail( Error::ERR_INVALID_PARAMETER, "descriptor field 'options' must be an object" );
        for (size_t i = 0; i < explicit_options->member_count(); ++i) {
            const StringView key = explicit_options->member_name( i );
            const Var* value     = explicit_options->member_value( i );
            if (value)
                merged.set_member( key, *value );
        }
    }

    for (size_t i = 0; i < parsed.member_count(); ++i) {
        const StringView key = parsed.member_name( i );
        if (is_reserved_member( key ))
            continue;
        const Var* value = parsed.member_value( i );
        if (value && !merged.member( key ))
            merged.set_member( key, *value );
    }

    _resource_name        = std::move( resource_name );
    _version              = version;
    _compile_dependencies = std::move( compile_dependencies );
    _install_dependencies = std::move( install_dependencies );
    _options              = std::move( merged );
    return Error::OK;
}

StringView ResourceCompileDescriptor::get_resource_name() const
{
    return _resource_name;
}

const std::optional<uint32_t>& ResourceCompileDescriptor::get_version() const noexcept
{
    return _version;
}

void ResourceCompileDescriptor::get_compile_dependencies(
    const PlatformPath& p_source_root, DynamicArray<PlatformPath>& p_out
) const
{
    for (auto& dependency : _compile_dependencies) {
        PlatformPath path( dependency );
        if (path.is_absolute()) {
            p_out.push_back( path.lexically_normal() );
            continue;
        }

        std::error_code ec;
        const PlatformPath from_root = ( p_source_root / path ).lexically_normal();
        p_out.push_back( from_root );
    }
}

void ResourceCompileDescriptor::get_install_dependencies( DynamicArray<fs::Path>& p_out ) const
{
    for (auto& dep : _install_dependencies)
        p_out.push_back( dep );
}

const Var& ResourceCompileDescriptor::get_data() const
{
    return _options;
}

const String& ResourceCompileDescriptor::get_error_message() const
{
    return _error_message;
}

} // namespace nc::tools
