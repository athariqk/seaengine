// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: ncore_tools/resources/compiler_registry.h

#pragma once

#include <ncore/foundation/collection.h>
#include <ncore/object/object_info.h>
#include <ncore_tools/export.h>

#include "compiler.h"

namespace nc::tools {

/**
 * @brief ResourceCompilerRegistry owns resource format compilers.
 */
class NCTOOLS_API ResourceCompilerRegistry : public Object {
    NCLASS( ResourceCompilerRegistry, Object )

public:
    static constexpr int MAX_COMPILERS = 64;

    ResourceCompilerRegistry();

    void register_compiler( const Ref<IResourceCompiler>& p_compiler );
    Ref<IResourceCompiler> find_compiler( StringView p_resource_name ) const;

    Span<const Ref<IResourceCompiler>> get_registered_compilers() const;

    bool recognizes_extension( StringView p_extension ) const;

    template<std::derived_from<IResourceCompiler> T, typename... TArgs>
        requires( std::constructible_from<T, TArgs...> )
    void register_compiler( TArgs&&... p_args )
    {
        register_compiler( Ref<T>::create( std::forward<TArgs>( p_args )... ) );
    }

private:
    int _num_compilers = 0;
    Array<Ref<IResourceCompiler>, MAX_COMPILERS> _compilers;
};

} // namespace nc::tools
