// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: typedb.h

#pragma once

#include <ncore/utils/assert.h>

#include "typeinfo.h"

namespace nc {

/**
 * @brief A global registry of reflected types and classes.
 * Equivalent to Godot's ClassDB.
 */
class NCAPI TypeDB {
public:
    TypeDB( const TypeDB& )            = delete;
    TypeDB& operator=( const TypeDB& ) = delete;

    TypeDB( TypeDB&& )            = delete;
    TypeDB& operator=( TypeDB&& ) = delete;

    static TypeDB* get();

    /**
     * @brief Finish static registrations.
     *
     * This sets up type lookup cache and resolve type names.
     * Types are registered at CRT from generated TUs (and NC_IMPLEMENT_CLASS).
     * Type lookups may not work correctly if this was never called.
     */
    void initialize();

    void shutdown();

    //------------------------------------------------------------------------------

    /**
     * @brief Registers a TypeInfo subclass for a given type.
     * TInfo is the TypeInfo subclass to construct (e.g. RecordInfo, EnumInfo, etc).
     * TRefl is the actual type to reflect.
     *
     * @param name The identifying name for the type.
     * @param extra Arguments forwarded to the TypeInfo class/subclass constructor.
     */
    template<std::derived_from<types::TypeInfo> TInfo, typename TRefl, typename... TArgs>
    TInfo& register_type( StringView name, TArgs&&... extra ) noexcept
    {
        static TInfo& info = [&]() -> TInfo& {
            static TInfo instance(
                name.data(), types::detail::type_id<TRefl>(), sizeof( TRefl ), alignof( TRefl ),
                std::forward<TArgs>( extra )...
            );
            instance.next   = _type_list_head;
            _type_list_head = &instance;
            return instance;
        }();
        return info;
    }

    /**
     * @brief Registers a plain TypeInfo for primitives/fundamentals.
     *
     * @param name The name to register the primitive type under (e.g. "int", "float", etc).
     */
    template<typename T>
    types::TypeInfo& register_type( StringView name ) noexcept
    {
        static types::TypeInfo& info = [&]() -> types::TypeInfo& {
            static types::TTypeInfo<T> instance(
                name.data(), types::detail::type_id_from_name( name ), sizeof( T ), alignof( T )
            );
            instance.next   = _type_list_head;
            _type_list_head = &instance;
            return instance;
        }();
        return info;
    }

    /**
     * @brief Registers a pre-constructed TypeInfo instance.
     *
     * The caller owns the lifetime of the TypeInfo object (typically a
     * static-local). This overload is used by code-generated reflection
     * that doesn't have access to the reflected type T.
     */
    void register_type( types::TypeInfo* p_info ) noexcept;

    /**
     * @brief Attach (or defer) field metadata for a TypeId.
     *
     * Used by ncore-reflector for NC_COMPONENT types so fields land on the
     * winning ObjectClass regardless of static-init order. If the type is not
     * registered yet, fields are stashed and applied in initialize() (and when
     * register_type<TInfo,TRefl> later creates the ObjectClass).
     *
     * Never overwrites non-empty fields (NPROPS / earlier provide_fields win).
     */
    void provide_fields( StringView p_type_name, const types::FieldInfo* begin, const types::FieldInfo* end ) noexcept;

    // TODO: add register_class<T>() helper method

    //------------------------------------------------------------------------------

    const types::TypeInfo* find( StringView p_type_name ) noexcept;
    const types::RecordInfo* find_record( StringView p_type_name ) noexcept;
    const types::TypeInfo& get_type( StringView p_type_name ) noexcept;

    /**
     * @brief Check if a type has been registered to TypeDB.
     */
    bool contains( StringView name ) noexcept;

    void to_string( String& out, const void* instance, StringView p_type_name ) noexcept;

    /**
     * @brief True when @p p_want is @p p_base or derived from it.
     *
     * Walks the RecordInfo parent chain by id (resolved_parent is only wired up in
     * TypeDB::get()->initialize(), so it cannot be trusted here).
     */
    bool is_derived_or_same( const types::RecordInfo* p_want, const types::RecordInfo* p_base );

    //------------------------------------------------------------------------------

    template<typename T>
    const types::TypeInfo* find() noexcept
    {
        return find( types::detail::type_name<T>() );
    }

    template<typename T>
    const types::RecordInfo* find_record() noexcept
    {
        return find_record( types::detail::type_name<T>() );
    }

    template<typename T>
    bool contains() noexcept
    {
        StringView name = types::detail::type_name<T>();
        return contains( name );
    }

    /**
     * @brief Retrieve the given type info from DB.
     *
     * This function hard exits if it can't find the record.
     */
    template<typename T>
    const types::TypeInfo& get_type() noexcept
    {
        return get_type( types::detail::type_name<T>() );
    }

    /**
     * @brief Return the given type's fully-qualifid name.
     */
    template<typename T>
    StringView get_type_name() noexcept
    {
        return types::detail::type_name<T>();
    }

    /**
     * @brief Return the hashed form of the given type's fully-qualified name.
     */
    template<typename T>
    const types::TypeId get_type_id() noexcept
    {
        return types::detail::type_id<T>();
    }

    /**
     * @brief Returns the named constant of the given enum value as a string.
     */
    template<typename T>
    const char* get_enum_name( const T* value ) noexcept
    {
        using RawType = std::remove_cv_t<std::remove_pointer_t<std::decay_t<T>>>;
        return static_cast<const types::EnumInfo&>( get_type<RawType>() ).get_name( value ).data();
    }

    // hard-exits version, mirroring get<T>()
    template<typename T>
    const types::RecordInfo& get_record() noexcept
    {
        const types::RecordInfo* c = find_record<T>();
        NC_ASSERT_MSG(
            c, std::format(
                   "Type '{}' is not found in the types registry. Call TypeDB::get()->initialize() first?",
                   types::detail::type_name<T>().data()
               )
                   .c_str()
        );
        return *c;
    }

    template<typename T>
    void to_string( String& out, const void* instance )
    {
        return to_string( out, instance, types::detail::type_name<T>() );
    }

    int get_types_hits()
    {
        return _type_query_hits;
    }

    void dump_types( String* out = nullptr ) const;

    class Iterator {
    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type        = const types::TypeInfo*;
        using difference_type   = std::ptrdiff_t;
        using pointer           = const types::TypeInfo**;
        using reference         = const types::TypeInfo*;

        explicit Iterator( const types::TypeInfo* p_ptr = nullptr ) : _current( p_ptr ) {}

        reference operator*() const;

        Iterator& operator++();
        Iterator operator++( int );

        bool operator==( const Iterator& other ) const;
        bool operator!=( const Iterator& other ) const;

    private:
        const types::TypeInfo* _current;
    };
    Iterator begin() const;
    Iterator end() const;

private:
    TypeDB();

    types::TypeInfo* _type_list_head;
    int _type_query_hits;

    HashMap<StringView, types::TypeInfo*> _type_cache;
    HashMap<StringView, std::pair<const types::FieldInfo*, const types::FieldInfo*>> _pending_fields;
};

} // namespace nc

//------------------------------------------------------------------------------

/**
 * @brief Marks a field for reflection.
 *
 * NC_PROPERTY() covers the common case (serializable + editable).
 * Additional PropertyFlags may be supplied and are additive:
 *   NC_PROPERTY( types::PropertyFlags::HIDDEN )
 *   NC_PROPERTY( READ_ONLY )
 *   NC_PROPERTY( HIDDEN | READ_ONLY )
 *
 * Both bare tokens and qualified forms are accepted:
 *   NC_PROPERTY( types::PropertyFlags::HIDDEN )
 *
 * Accessor-backed properties name the methods that mediate writes:
 *   NC_PROPERTY( GET( get_x ) | SET( set_x ) )
 *
 * The backing field stays real _storage (offsets, clone, replace, and
 * TypedPtr::field still see it), but writes routed through reflection
 * (inspector, archives, config) call the setter. A GET without SET makes the
 * property READ_ONLY. Accessors must be public; the getter must be const with
 * no parameters, and the setter must take one parameter matching the getter's
 * return type.
 *
 * The argument (if any) is stringified into the annotation and parsed by
 * ncore-reflector; it is not evaluated, so an unknown token produces a
 * generator warning instead of a C++ error.
 *
 * Registration of records is driven by the presence of NC_PROPERTY() fields
 * (plus NC_COMPONENT / NSTRUCT_V / Object inheritance paths). Struct-level
 * markers are not required.
 */
#if __has_cpp_attribute( clang::annotate )
#define NC_PROPERTY( ... ) __attribute__( ( annotate( "Reflect" __VA_OPT__( " " #__VA_ARGS__ ) ) ) )
#else
#define NC_PROPERTY( ... )
#endif

//------------------------------------------------------------------------------

#define NENUM_ELEMENT( EnumT, element )                                                                                \
    ::nc::types::EnumElement                                                                                           \
    {                                                                                                                  \
        #element, static_cast<int64_t>( EnumT::element )                                                               \
    }

#define NENUM( T, ... )                                                                                                  \
    static ::nc::types::EnumInfo& nc_enum_info_##T()                                                                     \
    {                                                                                                                    \
        static ::nc::types::EnumElement nc_enum_elems_##T[] = { __VA_ARGS__ };                                           \
        static ::nc::types::EnumInfo& ei                    = []() -> ::nc::types::EnumInfo& {                           \
            auto& e = ::nc::TypeDB::get()->register_type<::nc::types::EnumInfo, T>(                                      \
                ::nc::TypeDB::get()->get_type_name<T>()                                                                  \
            );                                                                                                           \
            e.elements_begin = nc_enum_elems_##T;                                                                        \
            e.elements_end   = nc_enum_elems_##T + ( sizeof( nc_enum_elems_##T ) / sizeof( ::nc::types::EnumElement ) ); \
            e.is_unsigned    = std::is_unsigned_v<std::underlying_type_t<T>>;                                            \
            return e;                                                                                                    \
        }();                                                                                                             \
        return ei;                                                                                                       \
    }                                                                                                                    \
    static const int nc_trig_enum_##T = ( nc_enum_info_##T(), 0 );

//------------------------------------------------------------------------------

#define NENUM_GET_NAME( p ) ::nc::TypeDB::get()->get_enum_name( p )
