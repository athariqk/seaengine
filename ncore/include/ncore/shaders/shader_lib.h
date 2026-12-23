// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: shader_lib.h

#pragma once

#include <ncore/foundation/collection.h>
#include <ncore/foundation/string.h>

namespace nc::ShaderLib {

struct NCAPI EmbeddedShaderModule {
    StringView name;
    Span<const std::byte> ir; // serialized Slang module IR.
};

/**
 * @brief Get module entries to the ncore's shader library in dependency order.
 */
Span<const EmbeddedShaderModule> NCAPI get_modules();

} // namespace nc::ShaderLib
