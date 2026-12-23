// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: variant_parser.h - text to Var parsing and back.

#pragma once

#include <ncore/foundation/collection.h>

#include "variant.h"

namespace nc {

/**
 * @brief Result details for the last parse_var() call.
 */
struct ParseDiagnostics {
    int line = 0; // 0 when the position is unknown
    String message;
};

/**
 * @brief Options for write_var().
 *
 * The defaults reproduce the config dialect: pretty-printed, brace-less root
 * sections, unquoted identifier keys and `=`. Strict JSON passes
 * `equal_sign = false`, `quote_keys = true`, `implicit_root = false` and
 * `null_non_finite = true`.
 */
struct WriteOptions {
    int indent_width     = 4;     // spaces per nesting level
    bool pretty          = true;  // newlines and indentation; false emits one line
    bool equal_sign      = true;  // `key = value` instead of `key: value`
    bool quote_keys      = false; // quote every object key
    bool implicit_root   = true;  // write an object root as brace-less sections
    bool null_non_finite = false; // NaN/Inf become `null` instead of `0`
};

/**
 * @brief Parse text into @p p_out.
 *
 * @return True on success.
 */
bool NCAPI parse_var( StringView p_text, Var& p_out, ParseDiagnostics* p_diag = nullptr );

/**
 * @brief Serialize @p p_value to text.
 */
String NCAPI write_var( const Var& p_value, const WriteOptions& p_options = {} );

} // namespace nc
