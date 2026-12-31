// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: shader_lib.cpp

#include <generated/include/ncore/shaders/canvas.gen.h>
#include <generated/include/ncore/shaders/common.gen.h>
#include <generated/include/ncore/shaders/ncore.gen.h>
#include <generated/include/ncore/shaders/spatial.gen.h>
#include <generated/include/ncore/shaders/utils.gen.h>

#include <ncore/shaders/shader_lib.h>

namespace nc::ShaderLib {

Span<const EmbeddedShaderModule> NCAPI get_modules()
{
    static const EmbeddedShaderModule modules[] = {
        { "common", { reinterpret_cast<const std::byte*>( g_common_slang_data ), g_common_slang_size } },
        { "utils", { reinterpret_cast<const std::byte*>( g_utils_slang_data ), g_utils_slang_size } },
        { "canvas", { reinterpret_cast<const std::byte*>( g_canvas_slang_data ), g_canvas_slang_size } },
        { "spatial", { reinterpret_cast<const std::byte*>( g_spatial_slang_data ), g_spatial_slang_size } },
        { "ncore", { reinterpret_cast<const std::byte*>( g_ncore_slang_data ), g_ncore_slang_size } },
    };
    return modules;
}

} // namespace nc::ShaderLib
