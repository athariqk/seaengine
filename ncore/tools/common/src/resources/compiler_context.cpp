// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: tools/common/src/resources/compiler_context.cpp

#include <filesystem>
#include <string>
#include <utility>

#include <ncore/utils/assert.h>
#include <ncore_tools/hashing/hash.h>
#include <ncore_tools/resources/compiler.h>
#include <ncore_tools/resources/compiler_context.h>
#include <ncore_tools/resources/compiler_registry.h>

namespace nc::tools {

uint64_t ResourceCompileInfo::calculate_combined_hash()
{
    Fnv1a64 hasher;

    if (descriptor) {
        hasher.update( static_cast<uint64_t>( 1 ) );
        hasher.update( static_cast<uint64_t>( compiler_version ) );
        if (const auto version = descriptor->get_version())
            hasher.update( static_cast<uint64_t>( *version ) );

        PlatformPath descriptor_file = source_file;
        descriptor_file += ".descriptor";
        if (!hasher.update_file( descriptor_file ) && error.empty()) {
            error = "failed to hash descriptor file '";
            error += descriptor_file.string();
            error += "'";
        }
    } else {
        hasher.update( static_cast<uint64_t>( 0 ) );
    }

    hasher.update( source_file_hash );
    for (auto& dep : dependencies) {
        if (dep) {
            const uint64_t hash = dep->calculate_combined_hash();
            hasher.update( hash );
        }
    }

    combined_hash = hasher.value();
    return combined_hash;
}

ResourceCompileContext::ResourceCompileContext(
    const Input& p_input, ResourceCompileDatabase& p_database, ResourceCompilerRegistry& p_registry
) :
    _database( p_database ),
    _registry( p_registry )
{
    _input.source_file = normalize_absolute( p_input.source_file );
    _input.source_root = normalize_absolute( p_input.source_root );
    _input.output_root = normalize_absolute( p_input.output_root );
}

ResourceCompileContext::~ResourceCompileContext() {}

bool ResourceCompileContext::is_valid() const
{
    return _resource_info != nullptr && _resource_info->error.empty();
}

const PlatformPath& ResourceCompileContext::get_input_path() const
{
    return _input.source_file;
}

const fs::Path& ResourceCompileContext::get_output_path() const
{
    NC_ASSERT( is_valid() );
    return _resource_info->output_path;
}

const Ref<ResourceCompileDescriptor> ResourceCompileContext::get_descriptor() const
{
    NC_ASSERT( is_valid() );
    return _resource_info->descriptor;
}

bool ResourceCompileContext::requires_compilation() const
{
    return _requires_compilation;
}

PlatformPath ResourceCompileContext::get_physical_output_path() const
{
    NC_ASSERT( is_valid() );

    const StringView relative = _resource_info->output_path.get_relative_path();
    const PlatformPath entry( std::string( relative.data(), relative.size() ) );
    return ( _input.output_root / entry ).lexically_normal();
}

uint64_t ResourceCompileContext::get_resource_hash() const
{
    return _resource_hash;
}

const PlatformPath& ResourceCompileContext::get_source_root() const
{
    return _input.source_root;
}

const PlatformPath& ResourceCompileContext::get_output_root() const
{
    return _input.output_root;
}

Ref<ResourceCompileInfo> ResourceCompileContext::create_resource_info(
    const Ref<ResourceCompileInfo>& p_parent, const PlatformPath& p_source_file
)
{
    const PlatformPath normalized = p_source_file.lexically_normal();
    auto result                   = Ref<ResourceCompileInfo>::create();
    result->source_file           = normalized;
    result->parent                = p_parent;

    // A dependency without a descriptor sidecar is a raw file dependency (for
    // example an include-only Slang file): it contributes its content hash to
    // the chain but produces no resource of its own.
    PlatformPath sidecar = normalized;
    sidecar += ".descriptor";
    std::error_code sidecar_ec;
    const bool has_sidecar = std::filesystem::is_regular_file( sidecar, sidecar_ec ) && !sidecar_ec;
    if (p_parent && !has_sidecar) {
        Fnv1a64 hasher;
        if (!hasher.update_file( normalized )) {
            result->error = "failed to hash compile dependency '";
            result->error += normalized.string();
            result->error += "'";
            return result;
        }
        result->source_file_hash = hasher.value();
        return result;
    }

    auto descriptor = Ref<ResourceCompileDescriptor>::create();
    if (Error err = descriptor->load( normalized ); NC_FAILED( err )) {
        result->error = descriptor->get_error_message();
        return result;
    }

    const StringView resource_name = descriptor->get_resource_name();
    NC_ASSERT_MSG( !resource_name.empty(), "resource descriptor must specify a type" );
    if (resource_name.empty()) {
        result->error = "resource descriptor does not specify a valid resource type";
        return result;
    }

    result->descriptor = descriptor;

    auto compiler = _registry.find_compiler( resource_name );
    if (!compiler) {
        result->error = "no compiler for resource: ";
        result->error.append( resource_name.data(), resource_name.size() );
        return result;
    }

    result->type             = compiler->get_resource_type();
    result->compiler_version = compiler->get_version();

    const PlatformPath relative = result->source_file.lexically_relative( _input.source_root );
    if (relative.empty()) {
        result->error = "invalid source file path for resource: ";
        result->error.append( resource_name.data(), resource_name.size() );
        return result;
    }

    auto output = ( "data" / relative ).generic_string();
    output += '.';
    output.append( result->type.to_string() );
    result->output_path = fs::Path( output );
    if (!result->output_path.is_valid()) {
        result->error = "failed to derive output path for resource: ";
        result->error.append( resource_name.data(), resource_name.size() );
        return result;
    }

    Fnv1a64 hasher;
    if (!hasher.update_file( result->source_file )) {
        result->error = "failed to hash source file '";
        result->error += result->source_file.string();
        result->error += "'";
        return result;
    }
    result->source_file_hash = hasher.value();

    DynamicArray<PlatformPath> dependencies;
    descriptor->get_compile_dependencies( _input.source_root, dependencies );
    compiler->get_additional_dependencies( _input.source_root, result->source_file, dependencies );

    for (auto& dep : dependencies) {
        // Skip invalid dependencies
        if (dep.empty()) {
            result->error = "invalid compile dependency encountered for file: ";
            result->error += result->source_file.string();
            return result;
        }

        PlatformPath normalized_dep = dep;
        if (!normalized_dep.is_absolute())
            normalized_dep = _input.source_root / normalized_dep;
        normalized_dep = normalized_dep.lexically_normal();

        // Skip resources already in the tree!
        if (!_unique_compile_dependencies.insert( normalized_dep ).second)
            continue;

        // Check for circular references
        auto node_to_check = result.get();
        while (node_to_check) {
            if (node_to_check->source_file == normalized_dep) {
                result->error = "circular dependency detected for file: ";
                result->error += normalized_dep.string();
                return result;
            }
            node_to_check = node_to_check->parent.get();
        }

        // Create dependency
        Ref<ResourceCompileInfo> dependency = create_resource_info( result, normalized_dep );
        result->dependencies.emplace_back( dependency );

        if (!dependency->error.empty()) {
            result->error = "Failed to create info for compile dependency: ";
            result->error += result->source_file.string();
            result->error += ", Reason: ";
            result->error += dependency->error;
            return result;
        }
    }

    return result;
}

void ResourceCompileContext::calculate_resource_hash()
{
    NC_ASSERT( _resource_info != nullptr );
    _resource_hash = _resource_info->calculate_combined_hash();
}

} // namespace nc::tools
