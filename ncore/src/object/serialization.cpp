// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: serialization.cpp

#include <istream>
#include <ostream>

#include <ncore/object/serialization.h>

namespace nc {

void ISerializable::serialize( BinaryWriter& p_writer ) const
{
    BinaryWriterVisitor v( p_writer );
    get_class_info().visit( const_cast<ISerializable*>( this ), &v );
}

void ISerializable::deserialize( BinaryReader& p_reader )
{
    BinaryReaderVisitor v( p_reader );
    get_class_info().visit( this, &v );
}

// -------------------------------------------------------------------------------------------

namespace {

// Sanity caps for corrupt-file protection while reading.
constexpr uint32_t MAX_ARRAY_COUNT   = 1u << 28; // 268M elements
constexpr uint32_t MAX_STRING_LENGTH = 1u << 26; // 64M chars

} // namespace

// -------------------------------------------------------------------------------------------

BinaryWriterVisitor::BinaryWriterVisitor( std::ostream& p_out, IReferenceHandler* p_ref_handler ) :
    out( p_out ), ref_handler( p_ref_handler )
{}

void BinaryWriterVisitor::put_u8( uint8_t v )
{
    out.write( reinterpret_cast<const char*>( &v ), sizeof( v ) );
    if (!out)
        ok = false;
}

void BinaryWriterVisitor::put_u32( uint32_t v )
{
    out.write( reinterpret_cast<const char*>( &v ), sizeof( v ) );
    if (!out)
        ok = false;
}

void BinaryWriterVisitor::put_u64( uint64_t v )
{
    out.write( reinterpret_cast<const char*>( &v ), sizeof( v ) );
    if (!out)
        ok = false;
}

void BinaryWriterVisitor::write_raw( const void* data, size_t n )
{
    if (!data || n == 0)
        return;
    out.write( static_cast<const char*>( data ), static_cast<std::streamsize>( n ) );
    if (!out)
        ok = false;
}

void BinaryWriterVisitor::reference( const types::RecordInfo* c, void* instance )
{
    if (ref_handler) {
        ref_handler->write_reference( *this, c, instance );
        return;
    }

    // Generic default: single-byte null marker. Keeps stream format stable.
    put_u8( 0 );
}

void BinaryWriterVisitor::array_begin( const types::TypeInfo*, const types::RecordInfo*, void*, int, int length )
{
    const uint32_t count = static_cast<uint32_t>( length );
    out.write( reinterpret_cast<const char*>( &count ), sizeof( count ) );
    if (!out)
        ok = false;
}

void BinaryWriterVisitor::primitive( const types::TypeInfo* t, void* instance )
{
    if (!instance) {
        ok = false; // would desync the stream — fail loudly
        return;
    }
    out.write( static_cast<const char*>( instance ), static_cast<std::streamsize>( t->size ) );
    if (!out)
        ok = false;
}

void BinaryWriterVisitor::primitive_array( const types::TypeInfo* elem_type, void* data, size_t count )
{
    if (count == 0)
        return;
    if (!data || !elem_type) {
        ok = false;
        return;
    }
    out.write( static_cast<const char*>( data ), static_cast<std::streamsize>( count * elem_type->size ) );
    if (!out)
        ok = false;
}

void BinaryWriterVisitor::string( const types::TypeInfo*, void* instance )
{
    if (!instance) {
        ok = false;
        return;
    }
    const auto* str       = static_cast<const String*>( instance );
    const uint32_t length = static_cast<uint32_t>( str->length() );
    out.write( reinterpret_cast<const char*>( &length ), sizeof( length ) );
    if (length > 0)
        out.write( str->c_str(), length );
    if (!out)
        ok = false;
}

// -------------------------------------------------------------------------------------------

BinaryReaderVisitor::BinaryReaderVisitor( std::istream& p_in, IReferenceHandler* p_ref_handler ) :
    in( p_in ), ref_handler( p_ref_handler )
{}

bool BinaryReaderVisitor::read_raw( void* dst, size_t n, const char* what )
{
    if (!ok)
        return false;
    const auto pos = static_cast<int64_t>( in.tellg() );
    in.read( static_cast<char*>( dst ), static_cast<std::streamsize>( n ) );
    if (!in) {
        fail(
            "reading {} ({} bytes at file offset {}): got {} bytes, {}", what, n, pos, in.gcount(),
            in.eof() ? "unexpected end of file" : "stream error"
        );
        return false;
    }
    return true;
}

uint8_t BinaryReaderVisitor::get_u8()
{
    uint8_t v = 0;
    read_raw( &v, sizeof v, "u8" );
    return v;
}

uint32_t BinaryReaderVisitor::get_u32()
{
    uint32_t v = 0;
    read_raw( &v, sizeof v, "u32" );
    return v;
}

uint64_t BinaryReaderVisitor::get_u64()
{
    uint64_t v = 0;
    read_raw( &v, sizeof v, "u64" );
    return v;
}

void BinaryReaderVisitor::class_begin( const types::RecordInfo* c, int )
{
    scope.push_back( c->name );
    field = nullptr;
    elem  = -1;
}

void BinaryReaderVisitor::class_end( const types::RecordInfo*, int )
{
    scope.pop_back();
    field = nullptr;
    elem  = -1;
}

void BinaryReaderVisitor::class_member( const types::FieldInfo* f, int )
{
    field = f;
    elem  = -1;
}

void BinaryReaderVisitor::reference( const types::RecordInfo* c, void* instance )
{
    if (ref_handler) {
        ref_handler->read_reference( *this, c, instance );
        return;
    }

    // Generic default: consume the null marker written by the no-handler writer path
    // and leave the slot empty.
    ( void ) get_u8();
    const types::IRefOps* ops = c ? c->as_ref() : nullptr;
    if (ops && instance) {
        ops->reset( instance );
    }
}

void BinaryReaderVisitor::array_begin(
    const types::TypeInfo*, const types::RecordInfo* container_type, void* container, int, int
)
{
    const uint32_t count = get_u32();
    if (!ok)
        return;
    if (count > MAX_ARRAY_COUNT) {
        fail( "array count {} exceeds limit {} (corrupt or out-of-sync stream)", count, MAX_ARRAY_COUNT );
        return;
    }
    if (container_type && container)
        container_type->resize( container, count );
}

void BinaryReaderVisitor::array_element( const types::TypeInfo*, int, int i )
{
    elem = i;
}

void BinaryReaderVisitor::primitive( const types::TypeInfo* t, void* instance )
{
    if (!instance) {
        fail( "null slot for primitive '{}'", t->name );
        return;
    }
    read_raw( instance, t->size, t->name );
}

void BinaryReaderVisitor::primitive_array( const types::TypeInfo* e, void* data, size_t count )
{
    if (count == 0)
        return;
    if (!data || !e) {
        fail( "null buffer for primitive array" );
        return;
    }
    read_raw( data, count * e->size, "primitive array" );
}

void BinaryReaderVisitor::string( const types::TypeInfo*, void* instance )
{
    if (!instance) {
        fail( "null slot for string" );
        return;
    }
    const uint32_t length = get_u32();
    if (!ok)
        return;
    if (length > MAX_STRING_LENGTH) {
        fail( "string length {} exceeds limit {} (corrupt or out-of-sync stream)", length, MAX_STRING_LENGTH );
        return;
    }
    String buffer;
    buffer.resize( length );
    if (length > 0 && !read_raw( buffer.data(), length, "string bytes" ))
        return;
    *static_cast<String*>( instance ) = std::move( buffer );
}

} // namespace nc
