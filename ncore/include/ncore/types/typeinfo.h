// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: typeinfo.h - type descriptors

#pragma once

#include <cstddef>

#include <ncore/foundation/collection.h>
#include <ncore/foundation/typedefs.h>

#include "types.h"

namespace nc {
class TypeDB;
class RefCounted;
} // namespace nc

namespace nc::types {

struct IRefOps;

struct NCAPI TypeInfo : public IValueOps {
    const char* name;
    TypeId id;
    size_t size;
    size_t alignment;
    TypeKind kind  = TypeKind::INVALID;
    TypeInfo* next = nullptr; // linked list, ptr to the next chain.

    TypeInfo() : name( nullptr ), id( TypeId::null() ), size( 0 ), alignment( 0 ) {}
    TypeInfo( const char* n, TypeId i, size_t sz, size_t align ) : name( n ), id( i ), size( sz ), alignment( align ) {}

    TypeInfo( const TypeInfo& )            = delete;
    TypeInfo& operator=( const TypeInfo& ) = delete;

    void construct( void* instance, const void* data = nullptr ) const override;
    void destruct( void* instance ) const override;
    void clone( const void* src, void* dst ) const override;
    void replace( const void* src, void* dst ) const override;

    /**
     * @brief Returns true if this type is a composite data structure (class, structs, etc).
     */
    bool is_record() const noexcept;
    bool is_primitive() const noexcept;
    bool is_integral() const noexcept;
    bool is_floating() const noexcept;
    bool is_string() const noexcept;
    bool is_enum() const noexcept;
    bool is_container() const noexcept;
    bool is_ref() const noexcept;

    /**
     * @brief Erased operations for a Ref<T> handle slot, or null.
     */
    virtual const IRefOps* as_ref() const noexcept;

    virtual void to_string( String& out, const void* instance ) const;
};

/**
 * @brief TypeInfo specialization for fundamental types.
 *
 * Infers the TypeKind at compile time via detail::kind_of<T>().
 */
template<typename T>
struct TTypeInfo : public TypeInfo {
    TTypeInfo( const char* n, TypeId i, size_t sz, size_t align ) : TypeInfo( n, i, sz, align )
    {
        kind = detail::kind_of<T>();
    }
};

//------------------------------------------------------------------------------

/**
 * @brief Erased write operation for an accessor-backed field.
 *
 * A null FieldInfo::ops means the field is plain storage. A non-null ops with a
 * null write is a getter-only (read-only) property: the value is still
 * materialized for readers, but no setter is invoked.
 */
struct NCAPI FieldOps {
    void ( *write )( void* owner, const void* in ) = nullptr;
};

struct NCAPI FieldInfo {
    StringView name;
    StringView type_name;
    size_t width;
    size_t offset;
    PropertyFlags flags;
    Qualifier qualifier;
    const FieldOps* ops = nullptr;

    const TypeInfo* get_type() const;

    /**
     * @brief True when this field is backed by an accessor pair (GET/SET).
     */
    bool has_accessors() const noexcept;

    /**
     * @brief True when a write can be routed through the setter.
     */
    bool has_setter() const noexcept;

    void* get_void_ptr( void* instance ) const noexcept;
    const void* get_void_ptr( const void* instance ) const noexcept;

    bool is( PropertyFlags f ) const noexcept;

    void to_string( String& out, const void* instance ) const;

    template<typename T>
    T get_as( void* instance ) const noexcept
    {
        T ret{};
        memcpy( &ret, static_cast<uint8_t*>( instance ) + offset, sizeof( T ) );
        return ret;
    }

    template<typename T>
    T get_as( const void* instance ) const noexcept
    {
        T ret{};
        memcpy( &ret, static_cast<const uint8_t*>( instance ) + offset, sizeof( T ) );
        return ret;
    }

    template<typename T>
    T* get_ptr( void* instance ) const noexcept
    {
        return reinterpret_cast<T*>( get_void_ptr( instance ) );
    }

    template<typename T>
    const T* get_ptr( const void* instance ) const noexcept
    {
        return reinterpret_cast<const T*>( get_void_ptr( instance ) );
    }
};

//------------------------------------------------------------------------------

/**
 * @brief Materializes an accessor-backed field for a write.
 *
 * Plain fields point at their storage. Accessor fields copy into a temporary so
 * a consumer can edit it and then call commit() to invoke the setter. Reads
 * keep using FieldInfo::get_void_ptr; only writes go through accessors.
 */
class NCAPI FieldValue {
public:
    FieldValue( const FieldInfo& p_field, void* p_instance );
    ~FieldValue();

    FieldValue( const FieldValue& )            = delete;
    FieldValue& operator=( const FieldValue& ) = delete;

    void* get() noexcept;

    const void* get() const noexcept;

    bool is_temporary() const noexcept;

    /**
     * @brief Invoke the field's setter with the (possibly edited) value.
     * @return true when a setter was called.
     */
    bool commit();

private:
    const FieldInfo* field = nullptr;
    void* owner            = nullptr;
    void* ptr              = nullptr;
    void* heap             = nullptr;
    bool temporary         = false;
    alignas( std::max_align_t ) std::byte inline_storage[128];
};

//------------------------------------------------------------------------------

struct NCAPI EnumElement {
    StringView name;
    int64_t value;
};

/**
 * @brief EnumInfo represents a reflected enumeration type.
 */
struct NCAPI EnumInfo : public TypeInfo {
    const EnumElement* elements_begin = nullptr;
    const EnumElement* elements_end   = nullptr;
    bool is_unsigned                  = false;

    EnumInfo() = default;
    EnumInfo( const char* type_name, TypeId t_id, size_t type_size, size_t align );

    Span<const EnumElement> elements() const noexcept;

    bool try_get_value( StringView enum_name, int64_t& out_value ) const noexcept;

    /**
     * @brief Reads the enum value at instance, honoring the enum's storage width.
     */
    int64_t get_value( const void* instance ) const noexcept;

    /**
     * @brief Writes the enum value at instance, honoring the enum's storage width.
     */
    void set_value( void* instance, int64_t value ) const noexcept;

    /**
     * @brief Return the name of an enum value as static string view.
     */
    StringView get_name( int64_t value ) const noexcept;

    /**
     * @brief Return the name of an enum as static string view.
     */
    StringView get_name( const void* instance ) const noexcept;

    void to_string( String& out, const void* instance ) const override;
};

//------------------------------------------------------------------------------

struct RecordVisitor;

/**
 * @brief RecordInfo represents a composite data structure (class, structs, etc).
 */
class NCAPI RecordInfo : public TypeInfo {
public:
    StringView parent_name;
    const FieldInfo* fields_begin = nullptr;
    const FieldInfo* fields_end   = nullptr;

    RecordInfo() = default;
    RecordInfo( const char* type_name, TypeId t_id, size_t type_size, size_t align );

    const RecordInfo* get_parent() const noexcept;

    size_t field_count() const noexcept;

    Span<const FieldInfo> fields() const noexcept;

    const FieldInfo* find_field( StringView n ) const noexcept;

    // --------------------------------------------------------------------------

    virtual const RecordInfo* dynamic_record( const void* ) const noexcept;
    virtual RefCounted* create_refcounted() const;

    // --------------------------------------------------------------------------

    virtual void visit(
        void* instance, RecordVisitor* visitor, PropertyFlags filter = static_cast<PropertyFlags>( 0xFFFF ),
        unsigned depth = 0
    ) const noexcept;

    virtual void visit_field(
        void* ptr, const FieldInfo* field, RecordVisitor* visitor, PropertyFlags filter, int depth, int array_elem = -1
    ) const noexcept;

    virtual void visit_array(
        void* ptr, const FieldInfo* field, RecordVisitor* visitor, PropertyFlags filter, unsigned depth
    ) const noexcept;

    /**
     * @brief Resize a container instance to @p length elements.
     */
    virtual void resize( void* instance, size_t length ) const noexcept;

    /**
     * @brief Element count of a container instance (0 for non-containers).
     */
    virtual size_t container_size( const void* ) const noexcept;

    /**
     * @brief Pointer to the first element of a container instance, or null.
     */
    virtual void* container_data( void* ) const noexcept;

    /**
     * @brief Element type of a container, or null.
     */
    virtual const TypeInfo* element_type() const noexcept;

    void to_string( String& out, const void* instance ) const override;

    void construct( void* instance, const void* data = nullptr ) const override;
    void destruct( void* instance ) const override;
    void clone( const void* src, void* dst ) const override;
    void replace( const void* src, void* dst ) const override;

private:
    friend class ::nc::TypeDB;
    const RecordInfo* resolved_parent = nullptr;
};

//------------------------------------------------------------------------------

struct NCAPI RecordVisitor {
    RecordVisitor()          = default;
    virtual ~RecordVisitor() = default;

    RecordVisitor( const RecordVisitor& )            = delete;
    RecordVisitor& operator=( const RecordVisitor& ) = delete;

    virtual void class_begin( const RecordInfo* c, int depth ) = 0;
    virtual void class_end( const RecordInfo* c, int depth )   = 0;
    virtual void class_member( const FieldInfo* f, int depth ) = 0;

    /**
     * @brief Begin/end a nested record value (not the inheritance chain).
     *
     * `class_begin`/`class_end` only mark the parent chain; a nested record
     * field is signalled here so structured formats can open an object.
     */
    virtual void record_begin( const RecordInfo* c, int depth );
    virtual void record_end( const RecordInfo* c, int depth );

    /**
     * @param container_type RTTI of the container being walked (RecordInfo /
     * VectorClass). Readers use it to call resize() before elements are
     * visited; writers ignore it.
     * @param container Address of the container itself (the vector instance, or
     * the inline array field for fixed arrays).
     */
    virtual void
    array_begin( const TypeInfo* t, const RecordInfo* container_type, void* container, int depth, int length ) = 0;
    virtual void array_end( const TypeInfo* t, int depth )                                                     = 0;
    virtual void array_element( const TypeInfo* t, int depth, int elem )                                       = 0;

    virtual void primitive( const TypeInfo* t, void* instance ) = 0;
    virtual void string( const TypeInfo* t, void* instance )    = 0;

    /**
     * @brief Visit a reference-counted handle slot (TypeKind::REF)
     */
    virtual void reference( const RecordInfo* c, void* instance );

    /**
     * @brief Bulk-visit `count` contiguous elements of `elem_type` at `data`.
     */
    virtual void primitive_array( const TypeInfo* elem_type, void* data, size_t count );

    /**
     * @brief True when the visitor writes into the slots it is given.
     *
     * RecordInfo::visit uses this to decide whether accessor-backed fields
     * should commit their temporary value through the setter. Readers return
     * true; writers keep the default.
     */
    virtual bool writes_values() const noexcept;

    /**
     * @brief True when a writing visitor failed and its slot must be discarded.
     */
    virtual bool failed() const noexcept;
};

/**
 * @brief Implements the IValueOps lifecycle (construct/destruct/clone/replace)
 * for a whole concrete C++ type T on top of any TypeInfo-derived Base.
 */
template<typename T, typename Base>
struct TypedLifecycle : Base {
    using Base::Base; // inherit (name, id, size, align) ctor

    void construct( void* instance, const void* data = nullptr ) const override
    {
        if constexpr (!std::is_abstract_v<T>) {
            if (data) {
                if constexpr (std::is_copy_constructible_v<T>) {
                    ::new ( instance ) T( *static_cast<const T*>( data ) );
                    return;
                }
                // data given but T isn't copyable: don't silently default-construct.
                NC_ASSERT_MSG( false, "construct(data) on a non-copy-constructible type" );
            }
            if constexpr (std::is_default_constructible_v<T>) {
                ::new ( instance ) T();
                return;
            }
        }
        Base::construct( instance, data );
    }

    void destruct( void* instance ) const override
    {
        if constexpr (!std::is_abstract_v<T>)
            static_cast<T*>( instance )->~T();
        else
            Base::destruct( instance );
    }

    void clone( const void* src, void* dst ) const override
    {
        if constexpr (!std::is_abstract_v<T> && std::is_copy_constructible_v<T>)
            ::new ( dst ) T( *static_cast<const T*>( src ) );
        else
            Base::clone( src, dst );
    }

    void replace( const void* src, void* dst ) const override
    {
        if constexpr (!std::is_abstract_v<T> && std::is_copy_assignable_v<T>)
            *static_cast<T*>( dst ) = *static_cast<const T*>( src );
        else
            Base::replace( src, dst );
    }
};

} // namespace nc::types
