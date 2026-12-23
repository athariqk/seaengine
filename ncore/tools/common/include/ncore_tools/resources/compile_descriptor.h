// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: ncore_tools/resources/compile_descriptor.h

#pragma once

#include <cstdint>
#include <optional>

#include <ncore/filesystem/path.h>
#include <ncore/foundation/collection.h>
#include <ncore/foundation/errors.h>
#include <ncore/object/object_info.h>
#include <ncore/types/variant.h>
#include <ncore_tools/export.h>
#include <ncore_tools/filesystem/path.h>

namespace nc::tools {

/**
 * @brief Parsed contents of a `<source>.descriptor` sidecar file.
 */
class NCTOOLS_API ResourceCompileDescriptor : public RefCounted {
    NCLASS( ResourceCompileDescriptor, RefCounted )

public:
    ResourceCompileDescriptor();

    /**
     * @brief Load the required `<p_source_file>.descriptor` sidecar.
     *
     * Returns `Error::ERR_FILE_NOT_FOUND` when the sidecar is missing.
     */
    Error load( const PlatformPath& p_source_file );

    StringView get_resource_name() const NC_LIFETIME_BOUND;

    const std::optional<uint32_t>& get_version() const noexcept;

    void get_compile_dependencies( const PlatformPath& p_source_root, DynamicArray<PlatformPath>& p_out ) const;

    void get_install_dependencies( DynamicArray<fs::Path>& p_out ) const;

    const Var& get_data() const NC_LIFETIME_BOUND;

    const String& get_error_message() const NC_LIFETIME_BOUND;

private:
    void reset();

    Error fail( Error p_error, String p_message );

private:
    String _resource_name;
    std::optional<uint32_t> _version;
    DynamicArray<String> _compile_dependencies;
    DynamicArray<fs::Path> _install_dependencies;
    Var _options = Var::object();
    String _error_message;
};

} // namespace nc::tools
