// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: ncore_tools/resources/compilers/truetype_font_compiler.h

#pragma once

#include <ncore_tools/resources/compiler.h>

namespace nc::tools {

class TrueTypeFontCompiler : public IResourceCompiler {
    NCLASS( TrueTypeFontCompiler, IResourceCompiler )

public:
    StringView get_resource_name() const override;
    ResourceTypeId get_resource_type() const override;
    bool is_handling_extension( StringView p_ext ) const override;

protected:
    Error compile_impl( const ResourceCompileContext& p_ctx ) const override;
};

} // namespace nc::tools
