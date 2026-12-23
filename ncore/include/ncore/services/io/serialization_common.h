// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: serialization_common.h

#pragma once

#include <sstream>

#include <ncore/types/typeinfo.h>

namespace nc::serial {

using StreamReader = std::basic_istringstream<char, std::char_traits<char>, NcAllocator<char>>;
using StreamWriter = std::basic_ostringstream<char, std::char_traits<char>, NcAllocator<char>>;

struct ArchiveTrace {
    bool ok = true;
    String error;                   // first failure only; later ones are fallout

    DynamicArray<StringView> scope; // class_begin/class_end stack
    const types::FieldInfo* field = nullptr;
    int elem                      = -1;

    String where() const;

    template<typename... Args>
    void fail( std::format_string<Args...> fmt, Args&&... args )
    {
        if (!ok)
            return; // keep the root cause
        ok    = false;
        error = std::format( "at {}: ", where() ) + std::format( fmt, std::forward<Args>( args )... );
    }
};

/**
 * @brief Pluggable strategy for serializing Ref<T> slots.
 *
 * When a reference() call occurs during visitation, the visitor delegates
 * to the handler (if provided).
 *
 * The handler is responsible for emitting a self-contained encoding for the
 * ref (e.g. null, path, RID, or any other scheme) using the visitor's low-level
 * put/get helpers. It must consume/produce exactly the bytes it needs so the
 * stream stays in sync.
 *
 * Without a handler, refs are persisted as a single-byte null marker and come
 * back empty on read.
 */
struct IReferenceHandler {
    virtual ~IReferenceHandler() = default;

    virtual void write_reference( types::RecordVisitor* w, const types::RecordInfo* c, const void* slot ) = 0;
    virtual void read_reference( types::RecordVisitor* r, const types::RecordInfo* c, const void* slot )  = 0;
};

} // namespace nc::serial
