// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: text_serialization.h - reflected record text serialization.

#pragma once

#include <ncore/foundation/collection.h>
#include <ncore/foundation/errors.h>
#include <ncore/types/typeinfo.h>

namespace nc::serial {

struct NCAPI TextSerializeOptions {
    bool pretty      = true; // Pretty-print with newlines and indentation.
    int indent_width = 2;    // Spaces per nesting level when `pretty` is set.
    bool emit_type   = true; // Emit a `"$type"` member naming the concrete record type.
};

/**
 * @brief Serialize a reflected record to text.
 *
 * The output is strict JSON: quoted keys, `:` separators and a braced root.
 * Numbers are written from the record's exact numeric fields, and non-finite
 * floats become `null`.
 *
 * @param p_type Record type of @p p_instance.
 * @param p_instance Object to read.
 * @param p_out Receives the text.
 *
 * @return OK on success, ERR_INVALID_PARAMETER when the instance is null or the
 *         record cannot be serialized.
 */
Error NCAPI serialize_text(
    const types::RecordInfo& p_type, const void* p_instance, String& p_out, const TextSerializeOptions& p_options = {}
);

/**
 * @brief Deserialize text into a reflected record instance.
 *
 * The parser accepts the Simplified JSON dialect (unquoted keys, comments,
 * optional commas, `=` for `:`), which is a superset of strict JSON. Fields
 * absent from the text keep their current value. Unknown members are warnings;
 * type mismatches and an unknown enumerator are errors.
 *
 * When the text has a `$type` member it must name @p p_type (full or base name).
 *
 * @param p_text Text document.
 * @param p_type Record type of @p p_instance.
 * @param p_instance Object to write.
 * @param p_error Optional human-readable failure reason.
 *
 * @return OK on success, ERR_INVALID_PARAMETER on bad input.
 */
Error NCAPI
deserialize_text( StringView p_text, const types::RecordInfo& p_type, void* p_instance, String* p_error = nullptr );

} // namespace nc::serial
