// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: tools/common/src/resources/compiler.cpp

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>

#include <ncore/foundation/string.h>
#include <ncore/services/io/resource_format_binary.h>
#include <ncore/utils/log.h>
#include <ncore_tools/filesystem/path.h>
#include <ncore_tools/resources/compile_database.h>
#include <ncore_tools/resources/compiler.h>
#include <ncore_tools/resources/compiler_context.h>

namespace nc::tools {

NC_IMPLEMENT_CLASS( IResourceCompiler, RefCounted )

namespace {

template<typename... Args>
String build_message( const Args&... p_parts )
{
    String message;
    ( void( message += p_parts ), ... );
    return message;
}

// Sets the failure state on the context and returns from the (void) function.
#define FAIL( p_ctx, p_error, ... )                                                                                    \
    do {                                                                                                               \
        ( p_ctx ).result      = ( p_error );                                                                           \
        ( p_ctx ).diagnostics = build_message( __VA_ARGS__ );                                                          \
        return;                                                                                                        \
    } while (0)

// Fails with the given error and message if the condition does not hold.
#define REQUIRE( p_ctx, p_cond, p_error, ... )                                                                         \
    do {                                                                                                               \
        if (!( p_cond ))                                                                                               \
            FAIL( p_ctx, p_error, __VA_ARGS__ );                                                                       \
    } while (0)

String path_text( const PlatformPath& p_path )
{
    return String( p_path.generic_string().c_str() );
}

String make_source_key( const PlatformPath& p_source, const PlatformPath& p_source_root )
{
    const PlatformPath relative = p_source.lexically_relative( p_source_root );
    if (relative.empty() || relative.is_absolute())
        return {};
    const PlatformPath::iterator first = relative.begin();
    if (first == relative.end() || *first == ".." || *first == ".")
        return {};

    const std::string generic = relative.generic_string();
    return str::to_lower_copy( StringView( generic.data(), generic.size() ) );
}

String make_output_entry( const fs::Path& p_output_path )
{
    const StringView relative = p_output_path.get_relative_path();
    return String( relative.data(), relative.size() );
}

void collect_dependency_keys(
    const Ref<ResourceCompileInfo>& p_info, const PlatformPath& p_source_root, DynamicArray<String>& p_out,
    HashSet<String>& p_seen
)
{
    if (!p_info)
        return;

    for (const Ref<ResourceCompileInfo>& dependency : p_info->dependencies) {
        if (!dependency)
            continue;

        if (is_path_under( dependency->source_file, p_source_root )) {
            String key = make_source_key( dependency->source_file, p_source_root );
            if (!key.empty() && p_seen.insert( key ).second)
                p_out.push_back( std::move( key ) );
        }

        collect_dependency_keys( dependency, p_source_root, p_out, p_seen );
    }
}

} // namespace

uint32_t IResourceCompiler::get_version() const
{
    return 1;
}

void IResourceCompiler::get_additional_dependencies(
    const PlatformPath& p_source_root, const PlatformPath& p_source_file, DynamicArray<PlatformPath>& p_out
) const
{
    UNUSED( p_source_root );
    UNUSED( p_source_file );
    UNUSED( p_out );
}

Error IResourceCompiler::save_resource(
    const Ref<IResource>& p_resource, const ResourceCompileContext& p_ctx, const ResourceHeader& p_header
) const
{
    ResourceBinaryData bytes;
    ResourceFormatSaverBinary saver;
    if (Error err = saver.serialize_resource( p_resource, &p_header, bytes ); NC_FAILED( err ))
        return err;

    const PlatformPath& output_path = p_ctx.get_physical_output_path();
    std::ofstream out( output_path, std::ios::binary | std::ios::trunc );
    if (!out.is_open()) {
        NC_LOG_ERROR_C( log::IO, "failed to open compiled output '{}'", path_text( output_path ) );
        return Error::ERR_FILE_CANT_OPEN;
    }

    if (!bytes.empty()) {
        out.write( reinterpret_cast<const char*>( bytes.data() ), static_cast<std::streamsize>( bytes.size() ) );
    }
    if (!out.good()) {
        NC_LOG_ERROR_C( log::IO, "failed to write compiled output '{}'", path_text( output_path ) );
        return Error::ERR_FILE_CANT_WRITE;
    }

    return Error::OK;
}

void IResourceCompiler::perform_up_to_date_check( ResourceCompileContext& p_ctx ) const
{
    p_ctx.result = Error::OK;
    p_ctx.diagnostics.clear();
    p_ctx._resource_info        = Ref<ResourceCompileInfo>();
    p_ctx._resource_hash        = 0;
    p_ctx._requires_compilation = false;
    p_ctx._unique_compile_dependencies.clear();

    REQUIRE( p_ctx, !p_ctx._input.source_file.empty(), Error::ERR_INVALID_PARAMETER, "input file path is empty" );
    REQUIRE( p_ctx, !p_ctx._input.source_root.empty(), Error::ERR_INVALID_PARAMETER, "source root path is empty" );
    REQUIRE( p_ctx, !p_ctx._input.output_root.empty(), Error::ERR_INVALID_PARAMETER, "output root path is empty" );
    REQUIRE(
        p_ctx, is_path_under( p_ctx._input.source_file, p_ctx._input.source_root ), Error::ERR_INVALID_PARAMETER,
        "source file '", path_text( p_ctx._input.source_file ), "' is not under source root '",
        path_text( p_ctx._input.source_root ), "'"
    );

    {
        std::error_code ec;
        const bool source_exists = std::filesystem::is_regular_file( p_ctx._input.source_file, ec );
        if (ec || !source_exists) {
            FAIL(
                p_ctx, Error::ERR_FILE_NOT_FOUND, "source file '", path_text( p_ctx._input.source_file ),
                "' does not exist"
            );
        }
    }

    auto root            = p_ctx.create_resource_info( nullptr, p_ctx._input.source_file );
    p_ctx._resource_info = root;
    if (!root)
        FAIL( p_ctx, Error::FAIL, "failed to create resource info for '", path_text( p_ctx._input.source_file ), "'" );
    if (!root->error.empty())
        FAIL( p_ctx, Error::ERR_INVALID_PARAMETER, root->error );

    REQUIRE( p_ctx, root->descriptor != nullptr, Error::ERR_INVALID_PARAMETER, "resource descriptor is missing" );
    REQUIRE(
        p_ctx, root->descriptor->get_resource_name() == get_resource_name(), Error::ERR_INVALID_PARAMETER,
        "resource descriptor type '", root->descriptor->get_resource_name(), "' does not match compiler '",
        get_resource_name(), "'"
    );
    REQUIRE(
        p_ctx, root->type == get_resource_type(), Error::ERR_INVALID_PARAMETER,
        "resource type does not match compiler '", get_resource_name(), "'"
    );
    REQUIRE( p_ctx, root->output_path.is_valid(), Error::ERR_INVALID_PARAMETER, "derived output path is invalid" );

    p_ctx.calculate_resource_hash();
    if (!root->error.empty())
        FAIL( p_ctx, Error::ERR_INVALID_PARAMETER, root->error );

    bool requires_compilation = true;
    if (!p_ctx.force_compilation && p_ctx._database.is_open()) {
        const String key   = make_source_key( root->source_file, p_ctx._input.source_root );
        const String entry = make_output_entry( root->output_path );

        ResourceCompileDatabase::Record record;
        if (!key.empty() && !entry.empty() && p_ctx._database.find( key, record )) {
            const bool matches = record.hash == p_ctx._resource_hash && record.output == entry;
            if (matches) {
                std::error_code ec;
                const PlatformPath output_path = p_ctx.get_physical_output_path();
                if (std::filesystem::is_regular_file( output_path, ec ) && !ec)
                    requires_compilation = false;
            }
        }
    }

    p_ctx._requires_compilation = requires_compilation;
    p_ctx.result                = Error::OK;
}

void IResourceCompiler::compile( ResourceCompileContext& p_ctx ) const
{
    // Preserve the failure diagnostics produced by the up-to-date check.
    if (p_ctx.result != Error::OK)
        return;

    REQUIRE( p_ctx, p_ctx.is_valid(), Error::ERR_INVALID_PARAMETER, "compile context is not prepared" );
    REQUIRE(
        p_ctx, p_ctx.requires_compilation(), Error::ERR_INVALID_PARAMETER,
        "resource is up to date, compilation is not required"
    );
    REQUIRE( p_ctx, !p_ctx.get_input_path().empty(), Error::ERR_INVALID_PARAMETER, "input file path is empty" );
    REQUIRE( p_ctx, !p_ctx.get_source_root().empty(), Error::ERR_INVALID_PARAMETER, "source root path is empty" );
    REQUIRE( p_ctx, !p_ctx.get_output_root().empty(), Error::ERR_INVALID_PARAMETER, "output root path is empty" );
    REQUIRE(
        p_ctx, is_path_under( p_ctx.get_input_path(), p_ctx.get_source_root() ), Error::ERR_INVALID_PARAMETER,
        "source file '", path_text( p_ctx.get_input_path() ), "' is not under source root '",
        path_text( p_ctx.get_source_root() ), "'"
    );

    const String resource_key = make_source_key( p_ctx._resource_info->source_file, p_ctx._input.source_root );
    REQUIRE( p_ctx, !resource_key.empty(), Error::ERR_INVALID_PARAMETER, "could not derive resource key" );

    const String output_entry = make_output_entry( p_ctx._resource_info->output_path );
    REQUIRE( p_ctx, !output_entry.empty(), Error::ERR_INVALID_PARAMETER, "could not derive output entry" );

    DynamicArray<String> dependency_keys;
    {
        HashSet<String> seen;
        collect_dependency_keys( p_ctx._resource_info, p_ctx._input.source_root, dependency_keys, seen );
    }
    const Span<const String> dependency_span( dependency_keys.data(), dependency_keys.size() );

    const PlatformPath output_path = p_ctx.get_physical_output_path();
    if (output_path.empty())
        FAIL( p_ctx, Error::ERR_INVALID_PARAMETER, "physical output path is empty" );

    if (output_path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories( output_path.parent_path(), ec );
        if (ec) {
            FAIL(
                p_ctx, Error::ERR_FILE_CANT_WRITE, "failed to create output directory '",
                path_text( output_path.parent_path() ), "': ", String( ec.message().c_str() )
            );
        }
    }

    const Error compile_error = compile_impl( p_ctx );
    if (compile_error != Error::OK) {
        p_ctx.result = compile_error;
        if (p_ctx.diagnostics.empty()) {
            p_ctx.diagnostics = build_message(
                "failed to compile '", path_text( p_ctx._input.source_file ),
                "': ", String( get_error_string( compile_error ) )
            );
        }

        if (p_ctx._database.is_open()) {
            if (Error db_error = p_ctx._database.store_failure( resource_key, dependency_span );
                NC_FAILED( db_error )) {
                NC_LOG_ERROR_C(
                    log::IO, "failed to update compilation database after compile failure for '{}': {}",
                    resource_key.c_str(), get_error_string( db_error )
                );
            }
        }
        return;
    }

    p_ctx.result = Error::OK;
    p_ctx.diagnostics.clear();

    if (p_ctx._database.is_open()) {
        ResourceCompileDatabase::Record record;
        record.resource = resource_key;
        record.output   = output_entry;
        record.hash     = p_ctx._resource_hash;

        if (Error db_error = p_ctx._database.store( record, dependency_span ); NC_FAILED( db_error )) {
            p_ctx.result      = db_error;
            p_ctx.diagnostics = build_message(
                "compiled '", path_text( p_ctx._input.source_file ),
                "' but failed to write compilation database record: ", String( get_error_string( db_error ) )
            );
        }
    }
}

} // namespace nc::tools
