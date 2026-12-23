// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: binary_serialization.h

#pragma once

#include "serialization_common.h"

namespace nc::serial {

// ----------------------------------------------------------------------------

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
