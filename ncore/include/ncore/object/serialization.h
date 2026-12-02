// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: serialization.h

#pragma once

#include <sstream>

#include "../core/memory.h"
#include "object_info.h"

namespace nc {

using BinaryReader = std::basic_istringstream<char, std::char_traits<char>, NcAllocator<char>>;
using BinaryWriter = std::basic_ostringstream<char, std::char_traits<char>, NcAllocator<char>>;

/**
 * @brief Classes inheriting ISerializable defines
 * serializable object via the reflection system.
 */
class ISerializable : public RefCounted {
    NCLASS( ISerializable, RefCounted )

public:
    virtual void serialize( BinaryWriter& p_writer ) const;
    virtual void deserialize( BinaryReader& p_reader );
};

// -------------------------------------------------------------------------------------------

struct ArchiveTrace {
    bool ok = true;
    String error;                   // first failure only; later ones are fallout

    DynamicArray<StringView> scope; // class_begin/class_end stack
    const types::FieldInfo* field = nullptr;
    int elem                      = -1;

    String where() const
    {
        String s;
        for (auto n : scope) {
            if (!s.empty())
                s += " > ";
            s += n;
        }
        if (field)
            s += std::format( ".{}", StringView( field->name.data(), field->name.size() ) );
        if (elem >= 0)
            s += std::format( "[{}]", elem );
        return s.empty() ? "<root>" : s;
    }

    template<typename... Args>
    void fail( std::format_string<Args...> fmt, Args&&... args )
    {
        if (!ok)
            return; // keep the root cause
        ok    = false;
        error = std::format( "at {}: ", where() ) + std::format( fmt, std::forward<Args>( args )... );
    }
};

// ----------------------------------------------------------------------------

class BinaryWriterVisitor;
class BinaryReaderVisitor;

/**
 * @brief Pluggable strategy for serializing Ref<T> slots.
 *
 * Binary*Visitor are intentionally generic and know nothing about resources,
 * assets, loaders, or stable identities. When a reference() call occurs during
 * visitation, the visitor delegates to the handler (if provided).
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

    virtual void write_reference( BinaryWriterVisitor& w, const types::RecordInfo* c, const void* slot ) = 0;
    virtual void read_reference( BinaryReaderVisitor& r, const types::RecordInfo* c, const void* slot )  = 0;
};

class BinaryWriterVisitor : public types::RecordVisitor {
public:
    /**
     * @brief Construct a writer that targets any ostream (file or memory).
     *
     * If a handler is supplied it will be used for all Ref<T> slots encountered.
     * Without a handler, Ref slots are written as a single-byte null marker.
     */
    BinaryWriterVisitor(
        std::ostream& p_out NC_LIFETIME_BOUND, IReferenceHandler* p_ref_handler NC_LIFETIME_BOUND = nullptr
    );

    void put_u8( uint8_t v );
    void put_u32( uint32_t v );
    void put_u64( uint64_t v );

    /// Write raw bytes (used by reference handlers for custom encodings).
    void write_raw( const void* data, size_t n );

    void class_begin( const types::RecordInfo*, int ) override {}
    void class_end( const types::RecordInfo*, int ) override {}
    void class_member( const types::FieldInfo*, int ) override {}

    /**
     * @brief Handle a Ref<T> slot.
     *
     * Delegates to the supplied IReferenceHandler if present. Otherwise emits
     * a default single-byte null marker so the stream format remains consistent.
     */
    void reference( const types::RecordInfo* c, void* instance ) override;

    void array_begin( const types::TypeInfo*, const types::RecordInfo*, void*, int, int length ) override;
    void array_end( const types::TypeInfo*, int ) override {}
    void array_element( const types::TypeInfo*, int, int ) override {}

    void primitive( const types::TypeInfo* t, void* instance ) override;

    void primitive_array( const types::TypeInfo* elem_type, void* data, size_t count ) override;

    void string( const types::TypeInfo*, void* instance ) override;

    bool success() const
    {
        return ok;
    }

private:
    std::ostream& out;
    IReferenceHandler* ref_handler = nullptr;
    bool ok                        = true;

    friend struct IReferenceHandler;
};

// ----------------------------------------------------------------------------

class BinaryReaderVisitor : public types::RecordVisitor, ArchiveTrace {
public:
    /**
     * @brief Construct a reader over any input stream.
     *
     * The optional handler (if supplied) is responsible for interpreting the
     * on-wire representation of Ref<T> slots.
     */
    BinaryReaderVisitor(
        std::istream& p_in NC_LIFETIME_BOUND, IReferenceHandler* p_ref_handler NC_LIFETIME_BOUND = nullptr
    );

    bool read_raw( void* dst, size_t n, const char* what );

    uint8_t get_u8();
    uint32_t get_u32();
    uint64_t get_u64();

    void class_begin( const types::RecordInfo* c, int ) override;
    void class_end( const types::RecordInfo*, int ) override;
    void class_member( const types::FieldInfo* f, int ) override;

    /**
     * @brief Handle a serialized Ref<T> slot.
     *
     * Delegates to the IReferenceHandler if one was provided. Otherwise consumes
     * the default null marker and clears the slot.
     */
    void reference( const types::RecordInfo* c, void* instance ) override;

    void
    array_begin( const types::TypeInfo*, const types::RecordInfo* container_type, void* container, int, int ) override;

    void array_end( const types::TypeInfo*, int ) override {}
    void array_element( const types::TypeInfo*, int, int i ) override;

    void primitive( const types::TypeInfo* t, void* instance ) override;

    void primitive_array( const types::TypeInfo* e, void* data, size_t count ) override;

    void string( const types::TypeInfo*, void* instance ) override;

    /// Forward error reporting so handlers can participate in ArchiveTrace.
    template<typename... Args>
    void fail( std::format_string<Args...> fmt, Args&&... args )
    {
        ArchiveTrace::fail( std::move( fmt ), std::forward<Args>( args )... );
    }

    bool success() const
    {
        return ok;
    }

    bool writes_values() const noexcept override
    {
        return true;
    }

    bool failed() const noexcept override
    {
        return !ok;
    }

private:
    std::istream& in;
    IReferenceHandler* ref_handler = nullptr;

    friend struct IReferenceHandler;
};

} // namespace nc
