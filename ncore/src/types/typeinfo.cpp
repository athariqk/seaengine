// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: typeinfo.cpp

#include <ncore/foundation/memory.h>
#include <ncore/types/typedb.h>

namespace nc::types {

namespace {

template<typename V>
V read_as( const void* instance )
{
    V v;
    std::memcpy( &v, instance, sizeof( V ) );
    return v;
}

} // namespace

// ======================================================================
// TypeInfo
// ======================================================================

void TypeInfo::construct( void* instance, const void* data ) const
{
    if (data)
        std::memcpy( instance, data, size );
    else
        std::memset( instance, 0, size );
}

void TypeInfo::destruct( void* ) const {}

void TypeInfo::clone( const void* src, void* dst ) const
{
    std::memcpy( dst, src, size );
}

void TypeInfo::replace( const void* src, void* dst ) const
{
    std::memcpy( dst, src, size );
}

bool TypeInfo::is_record() const noexcept
{
    return kind == TypeKind::RECORD || kind == TypeKind::VECTOR;
}

bool TypeInfo::is_primitive() const noexcept
{
    return kind >= TypeKind::BOOL && kind <= TypeKind::DOUBLE;
}

bool TypeInfo::is_integral() const noexcept
{
    return kind >= TypeKind::BOOL && kind <= TypeKind::UINT64;
}

bool TypeInfo::is_floating() const noexcept
{
    return kind == TypeKind::FLOAT || kind == TypeKind::DOUBLE;
}

bool TypeInfo::is_string() const noexcept
{
    return kind == TypeKind::STRING;
}

bool TypeInfo::is_enum() const noexcept
{
    return kind == TypeKind::ENUM;
}

bool TypeInfo::is_container() const noexcept
{
    return kind == TypeKind::VECTOR;
}

bool TypeInfo::is_ref() const noexcept
{
    return kind == TypeKind::REF;
}

const IRefOps* TypeInfo::as_ref() const noexcept
{
    return nullptr;
}

void TypeInfo::to_string( String& out, const void* instance ) const
{
    if (!instance) {
        out += "null";
        return;
    }

    switch (kind) {
        case TypeKind::BOOL:
            out += read_as<bool>( instance ) ? "true" : "false";
            break;
        case TypeKind::INT8:
            out += std::format( "{}", read_as<int8_t>( instance ) );
            break;
        case TypeKind::UINT8:
            out += std::format( "{}", read_as<uint8_t>( instance ) );
            break;
        case TypeKind::INT16:
            out += std::format( "{}", read_as<int16_t>( instance ) );
            break;
        case TypeKind::UINT16:
            out += std::format( "{}", read_as<uint16_t>( instance ) );
            break;
        case TypeKind::INT32:
            out += std::format( "{}", read_as<int32_t>( instance ) );
            break;
        case TypeKind::UINT32:
            out += std::format( "{}", read_as<uint32_t>( instance ) );
            break;
        case TypeKind::INT64:
            out += std::format( "{}", read_as<int64_t>( instance ) );
            break;
        case TypeKind::UINT64:
            out += std::format( "{}", read_as<uint64_t>( instance ) );
            break;
        case TypeKind::FLOAT:
            out += std::format( "{}", read_as<float>( instance ) );
            break;
        case TypeKind::DOUBLE:
            out += std::format( "{}", read_as<double>( instance ) );
            break;
        default:
            out += std::format( "{}", instance );
            break;
    }
}

// ======================================================================
// FieldInfo
// ======================================================================

const TypeInfo* FieldInfo::get_type() const
{
    return TypeDB::get()->find( type_name );
}

bool FieldInfo::has_accessors() const noexcept
{
    return ops != nullptr;
}

bool FieldInfo::has_setter() const noexcept
{
    return ops && ops->write != nullptr;
}

void* FieldInfo::get_void_ptr( void* instance ) const noexcept
{
    return instance ? static_cast<uint8_t*>( instance ) + offset : nullptr;
}

const void* FieldInfo::get_void_ptr( const void* instance ) const noexcept
{
    return instance ? static_cast<const uint8_t*>( instance ) + offset : nullptr;
}

bool FieldInfo::is( PropertyFlags f ) const noexcept
{
    return has_flag( flags, f );
}

FieldValue::FieldValue( const FieldInfo& p_field, void* p_instance ) : field( &p_field ), owner( p_instance )
{
    if (!p_instance || !p_field.ops) {
        ptr = p_field.get_void_ptr( p_instance );
        return;
    }

    // Raw pointers are plain scalar slots: FieldInfo::get_type() describes the
    // pointee, so construct/destruct must not run against the pointer slot.
    const bool is_pointer = p_field.qualifier.is_pointer();

    const TypeInfo* t = is_pointer ? nullptr : p_field.get_type();
    const size_t size = is_pointer ? p_field.width : ( t ? t->size : 0 );
    const size_t align =
        is_pointer ? alignof( void* ) : ( t && t->alignment ? t->alignment : alignof( std::max_align_t ) );

    if (size == 0) {
        ptr = p_field.get_void_ptr( p_instance );
        return;
    }

    if (size <= sizeof( inline_storage ) && align <= alignof( std::max_align_t )) {
        ptr = inline_storage;
    } else {
        heap = memalloc_aligned( size, align );
        ptr  = heap;
    }

    if (!ptr) {
        ptr = p_field.get_void_ptr( p_instance );
        return;
    }

    if (is_pointer)
        std::memcpy( ptr, p_field.get_void_ptr( p_instance ), size );
    else
        t->construct( ptr, p_field.get_void_ptr( p_instance ) );
    temporary = true;
}

FieldValue::~FieldValue()
{
    if (!temporary)
        return;

    const TypeInfo* t = field->get_type();
    if (t && !field->qualifier.is_pointer())
        t->destruct( ptr );

    if (heap) {
        const size_t align = field->qualifier.is_pointer()
                                 ? alignof( void* )
                                 : ( t && t->alignment ? t->alignment : alignof( std::max_align_t ) );
        memfree_align( heap, align );
    }
}

void* FieldValue::get() noexcept
{
    return ptr;
}

const void* FieldValue::get() const noexcept
{
    return ptr;
}

bool FieldValue::is_temporary() const noexcept
{
    return temporary;
}

bool FieldValue::commit()
{
    if (!temporary || !field->ops || !field->ops->write)
        return false;

    field->ops->write( owner, ptr );
    return true;
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wlifetime-safety-invalidation"
void FieldInfo::to_string( String& out, const void* instance ) const
{
    auto field_ptr = get_void_ptr( instance );
    auto& q        = qualifier;

    if (q.is_cstring) {
        out += std::format( "\"{}\"", *static_cast<const char* const*>( field_ptr ) );
        return;
    }

    auto type = get_type();
    if (!type) {
        out += "<unregistered>";
        return;
    }

    if (q.is_pointer()) {
        out += std::format( "{}", *static_cast<const void* const*>( field_ptr ) );
        return;
    }

    if (q.is_array()) {
        auto* cursor = static_cast<const uint8_t*>( field_ptr );
        out += "[";
        for (unsigned i = 0; i < q.array_length; ++i) {
            if (i)
                out += ", ";
            type->to_string( out, cursor );
            cursor += type->size;
        }
        out += "]";
        return;
    }

    type->to_string( out, field_ptr );
}
#pragma clang diagnostic pop

// ======================================================================
// RecordInfo
// ======================================================================

const RecordInfo* RecordInfo::dynamic_record( const void* ) const noexcept
{
    return this;
}

RefCounted* RecordInfo::create_refcounted() const
{
    return nullptr;
}

const FieldInfo* RecordInfo::find_field( StringView n ) const noexcept
{
    for (auto& f : fields())
        if (f.name == n)
            return &f;
    return nullptr;
}

RecordInfo::RecordInfo( const char* type_name, TypeId t_id, size_t type_size, size_t align ) :
    TypeInfo( type_name, t_id, type_size, align )
{
    kind = TypeKind::RECORD;
}

const RecordInfo* RecordInfo::get_parent() const noexcept
{
    return resolved_parent;
}

size_t RecordInfo::field_count() const noexcept
{
    return fields().size();
}

Span<const FieldInfo> RecordInfo::fields() const noexcept
{
    return { fields_begin, fields_end };
}

void RecordInfo::visit( void* instance, RecordVisitor* visitor, PropertyFlags filter, unsigned depth ) const noexcept
{
    if (!instance) {
        visitor->primitive( this, nullptr );
        return;
    }

    // walk up the parent chain first.
    if (resolved_parent) {
        resolved_parent->visit( instance, visitor, filter, depth );
    }

    visitor->class_begin( this, static_cast<int>( depth ) );
    for (auto& f : fields()) {
        if (f.qualifier.is_array()) {
            visit_array( f.get_void_ptr( instance ), &f, visitor, filter, depth + 1 );
            continue;
        }

        if (!f.has_accessors() || !visitor->writes_values()) {
            // Reads use the backing storage: for accessor-backed fields the
            // field is authoritative, so no temporary copy is needed.
            visit_field( f.get_void_ptr( instance ), &f, visitor, filter, static_cast<int>( depth + 1 ) );
            continue;
        }

        FieldValue value( f, instance );
        visit_field( value.get(), &f, visitor, filter, static_cast<int>( depth + 1 ) );
        if (!visitor->failed())
            value.commit();
    }
    visitor->class_end( this, static_cast<int>( depth ) );
}

void RecordInfo::visit_field(
    void* ptr, const FieldInfo* field, RecordVisitor* visitor, PropertyFlags filter, int depth, int array_elem
) const noexcept
{
    if (!has_any_flag( field->flags, filter ))
        return;

    auto& q = field->qualifier;
    auto t  = field->get_type();

    if (!t)
        return;

    if (q.is_array()) {
        visitor->array_element( t, depth, array_elem );
    } else {
        visitor->class_member( field, depth );
    }

    if (t->is_ref() && !q.is_pointer()) {
        visitor->reference( static_cast<const RecordInfo*>( t ), ptr );
    } else if (t->is_record() && !t->is_string()) {
        auto* c = static_cast<const RecordInfo*>( t );
        const bool structured = !c->is_container();
        if (q.is_pointer()) {
            auto* p = *static_cast<void* const*>( ptr );
            if (p) {
                if (structured)
                    visitor->record_begin( c, depth );
                c->visit( p, visitor, filter, static_cast<unsigned>( depth ) );
                if (structured)
                    visitor->record_end( c, depth );
            }
        } else if (c->is_ref()) {
            // Handles are never serialized as raw pointer bytes. Generalized visitors
            // ignore them; archives persist a path/RID instead.
            visitor->reference( c, ptr );
        } else {
            if (structured)
                visitor->record_begin( c, depth );
            c->visit( ptr, visitor, filter, static_cast<unsigned>( depth ) );
            if (structured)
                visitor->record_end( c, depth );
        }
    } else {
        if (t->is_string() || q.is_cstring) {
            visitor->string( t, ptr );
        } else {
            visitor->primitive( t, ptr );
        }
    }
}

void RecordInfo::visit_array(
    void* ptr, FieldInfo const* field, RecordVisitor* visitor, PropertyFlags filter, unsigned depth
) const noexcept
{
    if (!has_any_flag( field->flags, filter ))
        return;

    auto& q = field->qualifier;
    auto t  = field->get_type();

    visitor->class_member( field, static_cast<int>( depth ) );
    visitor->array_begin( t, this, ptr, static_cast<int>( depth ), static_cast<int>( q.array_length ) );

    auto* cursor = static_cast<uint8_t*>( ptr );
    for (unsigned i = 0; i < q.array_length; ++i) {
        visit_field( cursor, field, visitor, filter, static_cast<int>( depth + 1 ), static_cast<int>( i ) );
        cursor += t->size;
    }

    visitor->array_end( t, static_cast<int>( depth ) );
}

void RecordInfo::resize( void* instance, size_t length ) const noexcept
{
    // Fixed-size arrays and plain records are already sized correctly after
    // construction; readers just validate the stream count against
    // array_length. Only VectorClass needs a real resize.
    ( void ) instance;
    ( void ) length;
}

size_t RecordInfo::container_size( const void* ) const noexcept
{
    return 0;
}

void* RecordInfo::container_data( void* ) const noexcept
{
    return nullptr;
}

const TypeInfo* RecordInfo::element_type() const noexcept
{
    return nullptr;
}

void RecordInfo::construct( void* instance, const void* data ) const
{
    for (auto& f : fields()) {
        auto* src = static_cast<const uint8_t*>( f.get_void_ptr( data ) );
        auto* dst = static_cast<uint8_t*>( f.get_void_ptr( instance ) );

        // Pointer fields: only the pointer slot belongs to this object.
        // Never construct the pointee in-place — f.width is sizeof(T*),
        // not sizeof(*T) (constructing a large class here overflows the parent).
        if (f.qualifier.is_pointer()) {
            if (data)
                std::memcpy( dst, f.get_void_ptr( data ), f.width );
            else
                std::memset( dst, 0, f.width );
            continue;
        }
        auto* t = f.get_type();
        if (!t)
            continue;
        if (f.qualifier.is_array()) {
            const size_t elem_width = f.width / f.qualifier.array_length;
            for (uint32_t i = 0; i < f.qualifier.array_length; ++i) {
                t->construct( dst, src );
                dst += elem_width;
                if (src)
                    src += elem_width;
            }
        } else {
            t->construct( dst, src );
        }
    }
}

void RecordInfo::destruct( void* instance ) const
{
    for (auto& f : fields()) {
        // Raw pointers are non-owning — nothing to destroy.
        if (f.qualifier.is_pointer())
            continue;
        auto* t = f.get_type();
        if (!t)
            continue;
        auto* ptr = static_cast<uint8_t*>( f.get_void_ptr( instance ) );
        if (f.qualifier.is_array()) {
            for (uint32_t i = 0; i < f.qualifier.array_length; ++i) {
                t->destruct( ptr );
                ptr += f.width;
            }
        } else {
            t->destruct( ptr );
        }
    }
}

void RecordInfo::clone( const void* src, void* dst ) const
{
    for (auto& f : fields()) {
        auto* fsrc = static_cast<const uint8_t*>( f.get_void_ptr( src ) );
        auto* fdst = static_cast<uint8_t*>( f.get_void_ptr( dst ) );
        if (f.qualifier.is_pointer()) {
            std::memcpy( fdst, fsrc, f.width );
            continue;
        }
        auto* t = f.get_type();
        if (!t)
            continue;
        if (f.qualifier.is_array()) {
            for (uint32_t i = 0; i < f.qualifier.array_length; ++i) {
                t->clone( fsrc, fdst );
                fsrc += f.width;
                fdst += f.width;
            }
        } else {
            t->clone( fsrc, fdst );
        }
    }
}

void RecordInfo::replace( const void* src, void* dst ) const
{
    for (auto& f : fields()) {
        auto* fsrc = static_cast<const uint8_t*>( f.get_void_ptr( src ) );
        auto* fdst = static_cast<uint8_t*>( f.get_void_ptr( dst ) );
        if (f.qualifier.is_pointer()) {
            std::memcpy( fdst, fsrc, f.width );
            continue;
        }
        auto* t = f.get_type();
        if (!t)
            continue;
        if (f.qualifier.is_array()) {
            for (uint32_t i = 0; i < f.qualifier.array_length; ++i) {
                t->replace( fsrc, fdst );
                fsrc += f.width;
                fdst += f.width;
            }
        } else {
            t->replace( fsrc, fdst );
        }
    }
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wlifetime-safety-invalidation"
void RecordInfo::to_string( String& out, const void* instance ) const
{
    if (!instance) {
        out += String( name ) + "(null)";
        return;
    }

    out += name;
    out += "(";
    for (size_t i = 0; i < field_count(); ++i) {
        auto& f = fields()[i];
        if (i != 0)
            out += ", ";
        out += f.name;
        out += "=";
        f.to_string( out, instance );
    }
    out += ")";
}
#pragma clang diagnostic pop

// ======================================================================
// EnumInfo
// ======================================================================

EnumInfo::EnumInfo( const char* type_name, TypeId t_id, size_t type_size, size_t align ) :
    TypeInfo( type_name, t_id, type_size, align )
{
    kind = TypeKind::ENUM;
}

Span<const EnumElement> EnumInfo::elements() const noexcept
{
    return { elements_begin, elements_end };
}

bool EnumInfo::try_get_value( StringView enum_name, int64_t& out_value ) const noexcept
{
    for (const auto& elem : elements()) {
        if (elem.name == enum_name) {
            out_value = elem.value;
            return true;
        }
    }
    return false;
}

int64_t EnumInfo::get_value( const void* instance ) const noexcept
{
    if (!instance)
        return 0;
    switch (size) {
        case 1: {
            uint8_t u = 0;
            std::memcpy( &u, instance, 1 );
            return is_unsigned ? static_cast<int64_t>( u ) : static_cast<int64_t>( static_cast<int8_t>( u ) );
        }
        case 2: {
            uint16_t u = 0;
            std::memcpy( &u, instance, 2 );
            return is_unsigned ? static_cast<int64_t>( u ) : static_cast<int64_t>( static_cast<int16_t>( u ) );
        }
        case 4: {
            uint32_t u = 0;
            std::memcpy( &u, instance, 4 );
            return is_unsigned ? static_cast<int64_t>( u ) : static_cast<int64_t>( static_cast<int32_t>( u ) );
        }
        case 8: {
            uint64_t u = 0;
            std::memcpy( &u, instance, 8 );
            return is_unsigned ? static_cast<int64_t>( u ) : static_cast<int64_t>( static_cast<int64_t>( u ) );
        }
        default:
            return 0;
    }
}

void EnumInfo::set_value( void* instance, int64_t value ) const noexcept
{
    switch (size) {
        case 1: {
            uint8_t v = static_cast<uint8_t>( value );
            std::memcpy( instance, &v, sizeof( v ) );
            break;
        }
        case 2: {
            uint16_t v = static_cast<uint16_t>( value );
            std::memcpy( instance, &v, sizeof( v ) );
            break;
        }
        case 4: {
            uint32_t v = static_cast<uint32_t>( value );
            std::memcpy( instance, &v, sizeof( v ) );
            break;
        }
        case 8: {
            uint64_t v = static_cast<uint64_t>( value );
            std::memcpy( instance, &v, sizeof( v ) );
            break;
        }
        default:
            break;
    }
}

StringView EnumInfo::get_name( int64_t value ) const noexcept
{
    for (const auto& elem : elements()) {
        if (elem.value == value)
            return elem.name;
    }
    return "<unknown_enum_value>";
}

StringView EnumInfo::get_name( const void* instance ) const noexcept
{
    return get_name( get_value( instance ) );
}

void EnumInfo::to_string( String& out, const void* instance ) const
{
    if (!instance) {
        out += "null";
        return;
    }

    out += get_name( get_value( instance ) );
}

void RecordVisitor::reference( const RecordInfo* c, void* instance )
{
    ( void ) c;
    ( void ) instance;
}

void RecordVisitor::record_begin( const RecordInfo* c, int depth )
{
    ( void ) c;
    ( void ) depth;
}

void RecordVisitor::record_end( const RecordInfo* c, int depth )
{
    ( void ) c;
    ( void ) depth;
}

void RecordVisitor::primitive_array( const TypeInfo* elem_type, void* data, size_t count )
{
    auto bytes = static_cast<uint8_t*>( data );
    for (size_t i = 0; i < count; ++i)
        primitive( elem_type, bytes + i * elem_type->size );
}

bool RecordVisitor::writes_values() const noexcept
{
    return false;
}

bool RecordVisitor::failed() const noexcept
{
    return false;
}

} // namespace nc::types
