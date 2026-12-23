// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: ncore_tools/resources/compiler.h

#pragma once

#include <ncore/foundation/errors.h>
#include <ncore/object/object_info.h>
#include <ncore/services/io/resource.h>
#include <ncore/services/io/resource_header.h>
#include <ncore_tools/export.h>
#include <ncore_tools/filesystem/path.h>

namespace nc::tools {

class ResourceCompileContext;

/**
 * @brief Base class for asset compilers.
 */
class NCTOOLS_API IResourceCompiler : public RefCounted {
    NCLASS( IResourceCompiler, RefCounted )

public:
    /**
     * @brief Name of the resource produced by this compiler (e.g. `Image`, `Shader`).
     */
    virtual StringView get_resource_name() const = 0;
    /**
     * @brief The type of resource this compiler produces.
     */
    virtual ResourceTypeId get_resource_type() const             = 0;
    virtual bool is_handling_extension( StringView p_ext ) const = 0;
    /**
     * @brief Version of this compiler's output. Bump it when a change to the compiler
     * (or to the runtime format it writes) must rebuild everything it produced.
     */
    virtual uint32_t get_version() const;
    /**
     * @brief Optionally adds the source files `p_source_file` depends on to `p_out`.
     */
    virtual void get_additional_dependencies(
        const PlatformPath& p_source_root, const PlatformPath& p_source_file, DynamicArray<PlatformPath>& p_out
    ) const;

    /**
     * @brief Sets (re)compilation-required flag for a compilation context.
     */
    void perform_up_to_date_check( ResourceCompileContext& p_ctx ) const;

    /**
     * @brief Compile a source asset file from context inputs.
     */
    void compile( ResourceCompileContext& p_ctx ) const;

protected:
    /**
     * @brief Override this for the actual resource compilation implementation.
     */
    virtual Error compile_impl( const ResourceCompileContext& p_ctx ) const = 0;

    /**
     * @brief Serialize `p_resource` and write it to the context's physical output path.
     */
    Error save_resource(
        const Ref<IResource>& p_resource, const ResourceCompileContext& p_ctx, const ResourceHeader& p_header
    ) const;
};

} // namespace nc::tools
