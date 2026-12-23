// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: variant.cpp

#include <algorithm>
#include <utility>

#include <ncore/types/variant.h>
#include <ncore/utils/math.h>

namespace nc {

namespace {

struct Member {
    String name;
    Var value;
};

using VarArray  = DynamicArray<Var>;
using VarObject = DynamicArray<Member>;

} // namespace

Var::Var() noexcept = default;

Var::Var( std::nullptr_t ) noexcept {}

Var::Var( bool p_value )
{
    _type            = Type::BOOL;
    _payload.boolean = p_value;
}

Var::Var( double p_value )
{
    _type           = Type::NUMBER;
    _payload.number = p_value;
}

Var::Var( const char* p_value ) : Var( p_value ? StringView( p_value ) : StringView() ) {}

Var::Var( StringView p_value )
{
    String text;
    if (!p_value.empty())
        text.assign( p_value.data(), p_value.size() );

    _type         = Type::STRING;
    _payload.heap = new String( std::move( text ) );
}

Var::Var( String p_value )
{
    _type         = Type::STRING;
    _payload.heap = new String( std::move( p_value ) );
}

Var::Var( Object* p_object )
{
    _type           = Type::OBJECT_PTR;
    _payload.object = p_object;
}

Var::Var( const Var& p_other ) : _type( p_other._type ), _payload( p_other._payload )
{
    switch (_type) {
        case Type::STRING:
            _payload.heap = new String( *static_cast<const String*>( p_other._payload.heap ) );
            break;
        case Type::ARRAY:
            _payload.heap = new VarArray( *static_cast<const VarArray*>( p_other._payload.heap ) );
            break;
        case Type::OBJECT:
            _payload.heap = new VarObject( *static_cast<const VarObject*>( p_other._payload.heap ) );
            break;
        case Type::REFERENCE:
            _payload.reference.object->increment_ref();
            break;
        default:
            break;
    }
}

Var::Var( Var&& p_other ) noexcept : _type( p_other._type ), _payload( p_other._payload )
{
    p_other._type = Type::NIL;
}

Var& Var::operator=( const Var& p_other )
{
    if (this == &p_other)
        return *this;

    Var copy( p_other );
    *this = std::move( copy );
    return *this;
}

Var& Var::operator=( Var&& p_other ) noexcept
{
    if (this == &p_other)
        return *this;

    destroy_();

    _type         = p_other._type;
    _payload      = p_other._payload;
    p_other._type = Type::NIL;
    return *this;
}

Var::~Var()
{
    destroy_();
}

Var Var::object()
{
    Var value;
    value._type         = Type::OBJECT;
    value._payload.heap = new VarObject();
    return value;
}

Var Var::array()
{
    Var value;
    value._type         = Type::ARRAY;
    value._payload.heap = new VarArray();
    return value;
}

Var::Type Var::type() const noexcept
{
    return _type;
}

StringView Var::type_name( Type p_type ) noexcept
{
    switch (p_type) {
        case Type::NIL:
            return "null";
        case Type::BOOL:
            return "bool";
        case Type::NUMBER:
            return "number";
        case Type::STRING:
            return "string";
        case Type::ARRAY:
            return "array";
        case Type::OBJECT:
            return "object";
        case Type::OBJECT_PTR:
            return "object_ptr";
        case Type::REFERENCE:
            return "reference";
    }

    return "unknown";
}

bool Var::is_nil() const noexcept
{
    return _type == Type::NIL;
}

bool Var::is_bool() const noexcept
{
    return _type == Type::BOOL;
}

bool Var::is_number() const noexcept
{
    return _type == Type::NUMBER;
}

bool Var::is_string() const noexcept
{
    return _type == Type::STRING;
}

bool Var::is_array() const noexcept
{
    return _type == Type::ARRAY;
}

bool Var::is_object() const noexcept
{
    return _type == Type::OBJECT;
}

bool Var::is_object_ptr() const noexcept
{
    return _type == Type::OBJECT_PTR;
}

bool Var::is_reference() const noexcept
{
    return _type == Type::REFERENCE;
}

bool Var::as_bool( bool p_default ) const noexcept
{
    if (_type != Type::BOOL)
        return p_default;
    return _payload.boolean;
}

double Var::as_number( double p_default ) const noexcept
{
    if (_type != Type::NUMBER)
        return p_default;
    return _payload.number;
}

StringView Var::as_string( StringView p_default ) const
{
    if (_type != Type::STRING)
        return p_default;

    const auto& value = *static_cast<const String*>( _payload.heap );
    return StringView( value.data(), value.size() );
}

Object* Var::as_object() const noexcept
{
    switch (_type) {
        case Type::OBJECT_PTR:
            return _payload.object;
        case Type::REFERENCE:
            return _payload.reference.object;
        default:
            return nullptr;
    }
}

size_t Var::size() const noexcept
{
    switch (_type) {
        case Type::ARRAY:
            return static_cast<const VarArray*>( _payload.heap )->size();
        case Type::OBJECT:
            return static_cast<const VarObject*>( _payload.heap )->size();
        default:
            return 0;
    }
}

bool Var::empty() const noexcept
{
    return size() == 0;
}

const Var* Var::find( StringView p_dotted_path ) const noexcept
{
    if (p_dotted_path.empty())
        return nullptr;

    const Var* current = this;
    size_t start       = 0;
    for (;;) {
        if (!current || !current->is_object())
            return nullptr;

        const size_t dot     = p_dotted_path.find( '.', start );
        const size_t end     = dot == StringView::npos ? p_dotted_path.size() : dot;
        const StringView key = p_dotted_path.substr( start, end - start );
        if (key.empty())
            return nullptr;

        current = current->member( key );
        if (!current || dot == StringView::npos)
            return current;

        start = dot + 1;
    }
}

const Var* Var::member( StringView p_key ) const noexcept
{
    if (_type != Type::OBJECT)
        return nullptr;

    const auto& object = *static_cast<const VarObject*>( _payload.heap );
    for (const auto& member : object) {
        if (p_key == StringView( member.name.data(), member.name.size() ))
            return &member.value;
    }
    return nullptr;
}

const Var* Var::at( size_t p_index ) const noexcept
{
    if (_type != Type::ARRAY)
        return nullptr;

    const auto& array = *static_cast<const VarArray*>( _payload.heap );
    if (p_index >= array.size())
        return nullptr;
    return &array[p_index];
}

size_t Var::member_count() const noexcept
{
    if (_type != Type::OBJECT)
        return 0;
    return static_cast<const VarObject*>( _payload.heap )->size();
}

StringView Var::member_name( size_t p_index ) const
{
    if (_type != Type::OBJECT)
        return {};

    const auto& object = *static_cast<const VarObject*>( _payload.heap );
    if (p_index >= object.size())
        return {};
    return StringView( object[p_index].name.data(), object[p_index].name.size() );
}

const Var* Var::member_value( size_t p_index ) const noexcept
{
    if (_type != Type::OBJECT)
        return nullptr;

    const auto& object = *static_cast<const VarObject*>( _payload.heap );
    if (p_index >= object.size())
        return nullptr;
    return &object[p_index].value;
}

Var& Var::push( Var p_value )
{
    if (_type != Type::ARRAY) {
        destroy_();
        _type         = Type::ARRAY;
        _payload.heap = new VarArray();
    }

    auto& array = *static_cast<VarArray*>( _payload.heap );
    array.push_back( std::move( p_value ) );
    return array.back();
}

Var& Var::set_member( StringView p_key, Var p_value )
{
    if (p_key.empty())
        return *this;

    Var* slot = member_mut_( p_key );
    *slot     = std::move( p_value );
    return *slot;
}

Var& Var::set( StringView p_dotted_path, Var p_value )
{
    if (p_dotted_path.empty()) {
        *this = std::move( p_value );
        return *this;
    }

    Var* current = this;
    size_t start = 0;
    for (;;) {
        const size_t dot = p_dotted_path.find( '.', start );
        if (dot == StringView::npos) {
            const StringView leaf = p_dotted_path.substr( start );
            if (leaf.empty()) {
                *current = std::move( p_value );
                return *current;
            }
            return current->set_member( leaf, std::move( p_value ) );
        }

        const StringView key = p_dotted_path.substr( start, dot - start );
        if (key.empty()) {
            *current = std::move( p_value );
            return *current;
        }

        current = current->member_mut_( key );
        start   = dot + 1;
    }
}

bool Var::erase_member( StringView p_key )
{
    if (_type != Type::OBJECT)
        return false;

    auto& object  = *static_cast<VarObject*>( _payload.heap );
    const auto it = std::find_if( object.begin(), object.end(), [&]( const Member& p_member ) {
        return p_key == StringView( p_member.name.data(), p_member.name.size() );
    } );
    if (it == object.end())
        return false;

    object.erase( it );
    return true;
}

void Var::clear() noexcept
{
    destroy_();
}

Var* Var::member_mut_( StringView p_key )
{
    if (_type != Type::OBJECT) {
        destroy_();
        _type         = Type::OBJECT;
        _payload.heap = new VarObject();
    }

    auto& object = *static_cast<VarObject*>( _payload.heap );
    for (auto& member : object) {
        if (p_key == StringView( member.name.data(), member.name.size() ))
            return &member.value;
    }

    String name;
    if (!p_key.empty())
        name.assign( p_key.data(), p_key.size() );
    object.push_back( Member{ std::move( name ), Var() } );
    return &object.back().value;
}

void Var::destroy_() noexcept
{
    switch (_type) {
        case Type::STRING:
            delete static_cast<String*>( _payload.heap );
            break;
        case Type::ARRAY:
            delete static_cast<VarArray*>( _payload.heap );
            break;
        case Type::OBJECT:
            delete static_cast<VarObject*>( _payload.heap );
            break;
        case Type::REFERENCE:
            if (_payload.reference.object)
                _payload.reference.release( _payload.reference.object );
            break;
        default:
            break;
    }

    _type = Type::NIL;
}

bool Var::operator==( const Var& p_other ) const noexcept
{
    if (_type != p_other._type)
        return false;

    switch (_type) {
        case Type::NIL:
            return true;
        case Type::BOOL:
            return _payload.boolean == p_other._payload.boolean;
        case Type::NUMBER:
            return math::is_equal_approx( _payload.number, p_other._payload.number );
        case Type::STRING:
            return *static_cast<const String*>( _payload.heap ) == *static_cast<const String*>( p_other._payload.heap );
        case Type::ARRAY: {
            const auto& lhs = *static_cast<const VarArray*>( _payload.heap );
            const auto& rhs = *static_cast<const VarArray*>( p_other._payload.heap );
            if (lhs.size() != rhs.size())
                return false;
            for (size_t i = 0; i < lhs.size(); ++i) {
                if (!( lhs[i] == rhs[i] ))
                    return false;
            }
            return true;
        }
        case Type::OBJECT: {
            const auto& lhs = *static_cast<const VarObject*>( _payload.heap );
            const auto& rhs = *static_cast<const VarObject*>( p_other._payload.heap );
            if (lhs.size() != rhs.size())
                return false;
            for (size_t i = 0; i < lhs.size(); ++i) {
                if (lhs[i].name != rhs[i].name || !( lhs[i].value == rhs[i].value ))
                    return false;
            }
            return true;
        }
        case Type::OBJECT_PTR:
            return _payload.object == p_other._payload.object;
        case Type::REFERENCE:
            return _payload.reference.object == p_other._payload.reference.object;
    }

    return false;
}

} // namespace nc
