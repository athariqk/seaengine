// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: ncore_tools/resources/compiler_context.h

#pragma once

#include <ncore/foundation/collection.h>
#include <ncore/object/object_info.h>
#include <ncore/object/reference.h>
#include <ncore/services/io/resource.h>
#include <ncore_tools/export.h>
#include <ncore_tools/filesystem/path.h>

#include "compile_database.h"
#include "compile_descriptor.h"

namespace nc::tools {

class IResourceCompiler;
class ResourceCompilerRegistry;

class NCTOOLS_API ResourceCompileInfo : public RefCounted {
    NCLASS( ResourceCompileInfo, RefCounted )

public:
    uint64_t calculate_combined_hash();

public:
    ResourceTypeId type;
    Ref<ResourceCompileDescriptor> descriptor;
    Ref<ResourceCompileInfo> parent;
    PlatformPath source_file;
    uint64_t source_file_hash = 0;
    uint32_t compiler_version = 0;
    uint64_t combined_hash    = 0;
    fs::Path output_path;
    DynamicArray<Ref<ResourceCompileInfo>> dependencies;
    String error;
};

class NCTOOLS_API ResourceCompileContext {
    friend class IResourceCompiler;

public:
    struct Input {
        PlatformPath source_file;
        PlatformPath source_root;
        PlatformPath output_root;
    };

public:
    ResourceCompileContext(
        const Input& p_input, ResourceCompileDatabase& p_database, ResourceCompilerRegistry& p_registry
    );
    ~ResourceCompileContext();

    bool is_valid() const;

    const PlatformPath& get_input_path() const NC_LIFETIME_BOUND;
    const fs::Path& get_output_path() const NC_LIFETIME_BOUND;
    const Ref<ResourceCompileDescriptor> get_descriptor() const;
    bool requires_compilation() const;

    /*
     * @brief Physical output path under the output root for the compiled artifact.
     */
    PlatformPath get_physical_output_path() const;
    /*
     * @brief Combined dependency-chain hash calculated by perform_up_to_date_check().
     */
    uint64_t get_resource_hash() const;

    /*
     * @brief Get input's source root path.
     */
    const PlatformPath& get_source_root() const NC_LIFETIME_BOUND;
    /*
     * @brief Get input's output root path.
     */
    const PlatformPath& get_output_root() const NC_LIFETIME_BOUND;

private:
    Ref<ResourceCompileInfo>
    create_resource_info( const Ref<ResourceCompileInfo>& p_parent, const PlatformPath& p_source_file );
    void calculate_resource_hash();

public:
    bool force_compilation = false;
    Error result           = Error::FAIL;
    String diagnostics;

private:
    Input _input;
    ResourceCompileDatabase& _database;
    ResourceCompilerRegistry& _registry;

    // working data
    Ref<ResourceCompileInfo> _resource_info;
    HashSet<PlatformPath> _unique_compile_dependencies;
    uint64_t _resource_hash    = 0;
    bool _requires_compilation = false;
};

} // namespace nc::tools
