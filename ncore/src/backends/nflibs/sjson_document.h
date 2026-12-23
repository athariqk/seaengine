// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: sjson_document.h - private nflibs Simplified JSON codec.

#pragma once

#include <ncore/foundation/collection.h>
#include <ncore/types/variant.h>
#include <ncore/types/variant_parser.h>

namespace nc::backends::nflibs {

/**
 * @brief Parse Simplified JSON text into a Var tree.
 *
 * This is the only translation unit that talks to nflibs' config-data and
 * parser APIs; the resulting tree owns its values, so no nfcd document
 * escapes this layer.
 */
bool parse_sjson( StringView p_text, Var& p_out, ParseDiagnostics& p_diag );

/**
 * @brief Serialize a Var tree as Simplified JSON text.
 */
String write_sjson( const Var& p_value, const WriteOptions& p_options );

} // namespace nc::backends::nflibs
