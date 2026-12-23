// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: variant_bind.h - Var <-> reflected record binding.

#pragma once

#include <ncore/foundation/collection.h>

#include "variant.h"

namespace nc::types {

enum class BindSeverity : uint8_t {
    WARNING,
    ERROR,
};

struct BindDiagnostic {
    BindSeverity severity = BindSeverity::WARNING;
    String path;
    String message;
};

/**
 * @brief Collects document binding problems instead of asserting or logging
 * directly, so callers (config, editor, tests) decide what to do with them.
 */
struct BindDiagnostics {
    DynamicArray<BindDiagnostic> entries;

    bool empty() const noexcept
    {
        return entries.empty();
    }
    size_t count() const noexcept
    {
        return entries.size();
    }
    bool failed() const noexcept;

    void warn( StringView p_path, StringView p_message );
    void error( StringView p_path, StringView p_message );
    void clear() noexcept
    {
        entries.clear();
    }
};

struct BindOptions {
    /** Unknown object members become errors instead of warnings. */
    bool strict_unknown = false;

    /** Type mismatches, unknown enumerators and length mismatches become errors. */
    bool strict_values = false;

    /** Report fields that are absent from the document. */
    bool warn_missing = false;

    /** Seed the binding temporary from the destination instead of default values. */
    bool keep_existing = false;
};

struct RecordWriteOptions {
    /** Emit a `"$type"` member naming the concrete record. */
    bool emit_type = false;
};

/**
 * @brief Read the section named after @p p_type into @p p_instance.
 *
 * Fields missing from the document keep the value they have after default
 * construction. Values are read into a temporary and only assigned over
 * @p p_instance when the walk produced no hard errors, so a malformed section
 * never leaves a partially updated object behind.
 *
 * Pointer-qualified fields are ignored (a document never owns a pointee).
 * `Ref<T>` handles are left untouched; resource handles are runtime state and
 * need a path/RID codec to participate in documents. Members whose name starts
 * with `$` (for example `$type`) are reserved tags and are not reported as
 * unknown fields.
 *
 * @param p_root Document root object.
 * @param p_record Reflected record to read.
 * @param p_options Binding policy.
 * @param p_diag Optional diagnostics sink.
 * @return False when @p p_type/@p p_instance is invalid or a hard error was
 *         reported.
 */
bool NCAPI read_record(
    const Var& p_root, TypedPtr p_record, const BindOptions& p_options = {}, BindDiagnostics* p_diag = nullptr
);

/**
 * @brief Read a document node that represents the record itself.
 *
 * Unlike read_record(), no named section is looked up: @p p_node is the record
 * object (the shape JSON-style documents use). Missing fields keep the value
 * they have after default construction, or the current value when
 * `BindOptions::keep_existing` is set.
 */
bool NCAPI read_instance(
    const Var& p_node, TypedPtr p_record, const BindOptions& p_options = {}, BindDiagnostics* p_diag = nullptr
);

/**
 * @brief Write @p p_instance into the section named after @p p_type.
 *
 * The section is replaced wholesale so fields removed from the reflected type
 * do not linger in the document. Other sections are left untouched.
 *
 * Pointer and `Ref<T>` fields are omitted: they identify runtime objects, not
 * values. A future codec can encode resource references as paths.
 *
 * @return False when @p p_type/@p p_instance is invalid.
 */
bool NCAPI write_record( Var& p_root, ConstTypedPtr p_record, BindDiagnostics* p_diag = nullptr );

/**
 * @brief Write @p p_record as a standalone object.
 *
 * Unlike write_record(), no section wrapper is added: @p p_out is the record
 * object itself. `RecordWriteOptions::emit_type` prepends a `"$type"` member
 * naming the concrete record.
 */
bool NCAPI write_instance(
    Var& p_out, ConstTypedPtr p_record, const RecordWriteOptions& p_options = {}, BindDiagnostics* p_diag = nullptr
);

} // namespace nc::types
