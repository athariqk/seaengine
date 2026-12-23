// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: typedb.cpp

#include <ncore/types/typedb.h>
#include <ncore/utils/assert.h>
#include <ncore/utils/log.h>

namespace nc {

// ======================================================================
// TypeDB
// ======================================================================

TypeDB::TypeDB() = default;

TypeDB* TypeDB::get()
{
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wexit-time-destructors"
    static TypeDB instance;
#pragma clang diagnostic pop
    return &instance;
}

void TypeDB::initialize()
{
    auto& cache = _type_cache;
    for (auto* c = _type_list_head; c; c = c->next) {
        if (cache.find( c->name ) == cache.end()) {
            cache[c->name] = c;
            // enable this tracing once we figure out how to apply log level BEFORE TypeDB itself is inited.
            // see ConfigFile for context.
            // NC_LOG_TRACE( "TypeDB: cached a statically registered type '{}'", c->name );
        }
    }

    auto& pending = _pending_fields;
    if (!pending.empty()) {
        for (auto& [id, range] : pending) {
            auto it = cache.find( id );
            if (it == cache.end())
                continue;
            if (auto* rec = dynamic_cast<types::RecordInfo*>( it->second ); rec && !rec->fields_begin && range.first) {
                rec->fields_begin = range.first;
                rec->fields_end   = range.second;
            }
        }
        pending.clear();
    }

    for (auto* c = _type_list_head; c; c = c->next) {
        if (!c->is_record())
            continue;
        auto* r            = static_cast<types::RecordInfo*>( c );
        r->resolved_parent = find_record( r->parent_name );
    }
}

void TypeDB::shutdown()
{
    _type_cache.clear();
    _pending_fields.clear();
}

void TypeDB::register_type( types::TypeInfo* p_info ) noexcept
{
    if (!p_info)
        return;
    p_info->next    = _type_list_head;
    _type_list_head = p_info;
}

const types::TypeInfo* TypeDB::find( StringView p_type_name ) noexcept
{
    if (p_type_name.empty())
        return nullptr;

    auto& map = _type_cache;
    auto it   = map.find( p_type_name );
    if (it != map.end()) {
        _type_query_hits++;
        return it->second;
    }

    // ncore-reflector spells a string field's *element* type as the full
    // `std::basic_string<...>` specialization, while StringClass is registered
    // under the aliased `nc::String` key. Map the spelling back so containers of
    // strings (DynamicArray<String>, ...) resolve their element type.
    const bool looks_like_string =
        p_type_name.rfind( "std::basic_string<", 0 ) == 0 || p_type_name.rfind( "std::__cxx11::basic_string<", 0 ) == 0;

    if (looks_like_string) {
        if (auto alias = map.find( "nc::String" ); alias != map.end())
            return alias->second;
    }

    NC_LOG_WARN( "TypeDB: type name='{}' not found, has it been registered?", p_type_name );
    return nullptr;
}

const types::RecordInfo* TypeDB::find_record( StringView p_type_name ) noexcept
{
    const types::TypeInfo* t = find( p_type_name );
    if (!t)
        return nullptr;
    if (!t->is_record()) {
        NC_LOG_WARN( "Registry: type name='{}' is found but is not a record type", t->name );
        return nullptr;
    }
    return static_cast<const types::RecordInfo*>( t );
}

const types::TypeInfo& TypeDB::get_type( StringView p_type_name ) noexcept
{
    auto* p = find( p_type_name );
    NC_ASSERT_MSG( p != nullptr, std::format( "Type '{}' is not found in the types registry.", p_type_name ).c_str() );
    return *p;
}

bool TypeDB::contains( StringView name ) noexcept
{
    return _type_cache.contains( name );
}

void TypeDB::to_string( String& out, const void* instance, StringView p_type_name ) noexcept
{
    auto t = find( p_type_name );
    if (!t) {
        out = "UnknownType";
        return;
    }
    return t->to_string( out, instance );
}

bool TypeDB::is_derived_or_same( const types::RecordInfo* p_want, const types::RecordInfo* p_base )
{
    if (!p_want || !p_base)
        return false;

    for (const types::RecordInfo* r = p_want; r;) {
        if (r == p_base || r->id == p_base->id)
            return true;
        const types::TypeInfo* parent = find( r->parent_name );
        r = parent && parent->is_record() ? static_cast<const types::RecordInfo*>( parent ) : nullptr;
    }
    return false;
}

void TypeDB::provide_fields(
    StringView p_type_name, const types::FieldInfo* begin, const types::FieldInfo* end
) noexcept
{
    // Prefer attaching to the current cache winner (ObjectClass or plain).
    auto it = _type_cache.find( p_type_name );
    if (it != _type_cache.end()) {
        if (auto* rec = dynamic_cast<types::RecordInfo*>( it->second ); rec && !rec->fields_begin) {
            rec->fields_begin = begin;
            rec->fields_end   = end;
            return;
        }
        // Winner already has fields (NPROPS or earlier provide_fields) — keep them.
        return;
    }

    // Not cached yet: walk the list in case a RecordInfo is linked but not cached.
    for (auto* c = _type_list_head; c; c = c->next) {
        if (p_type_name.compare( c->name ) != 0)
            continue;
        if (auto* rec = dynamic_cast<types::RecordInfo*>( c ); rec && !rec->fields_begin) {
            rec->fields_begin        = begin;
            rec->fields_end          = end;
            _type_cache[p_type_name] = rec;
            return;
        }
        return;
    }

    // Defer until register_type/initialize creates or caches the type.
    _pending_fields[p_type_name] = { begin, end };
}

TypeDB::Iterator::reference TypeDB::Iterator::operator*() const
{
    return _current;
}

TypeDB::Iterator& TypeDB::Iterator::operator++()
{
    if (_current) {
        _current = _current->next;
    }
    return *this;
}

TypeDB::Iterator TypeDB::Iterator::operator++( int )
{
    Iterator temp = *this;
    ++( *this );
    return temp;
}

bool TypeDB::Iterator::operator==( const Iterator& other ) const
{
    return _current == other._current;
}

bool TypeDB::Iterator::operator!=( const Iterator& other ) const
{
    return _current != other._current;
}

void TypeDB::dump_types( String* out ) const
{
    auto emit = [&]( StringView line ) {
        if (out) {
            *out += line;
            *out += '\n';
        } else {
            NC_LOG_INFO( "{}", line );
        }
    };

    size_t total   = 0;
    size_t records = 0;
    size_t enums   = 0;
    size_t others  = 0;

    emit( "==== TypeDB registered types ====" );

    for (const types::TypeInfo* t = _type_list_head; t; t = t->next) {
        ++total;

        String line;
        line += std::format( "  {:<48}  size={:<4} align={:<2}", t->name, t->size, t->alignment );

        if (t->is_record()) {
            ++records;
            const auto* r            = static_cast<const types::RecordInfo*>( t );
            const size_t field_count = ( r->fields_begin && r->fields_end ) ? ( r->fields_end - r->fields_begin ) : 0;

            line += std::format(
                "  [Record] fields={} parent={}", field_count, r->parent_name.empty() ? "(none)" : r->parent_name
            );
        } else if (dynamic_cast<const types::EnumInfo*>( t )) {
            ++enums;
            const auto* e = static_cast<const types::EnumInfo*>( t );
            const size_t elem_count =
                ( e->elements_begin && e->elements_end ) ? ( e->elements_end - e->elements_begin ) : 0;
            line += std::format( "  [Enum] elements={}", elem_count );
        } else {
            ++others;
            line += "  [Type]";
        }

        emit( line );
    }

    emit(
        std::format(
            "---- {} types ({} records, {} enums, {} other)  cache_hits={}", total, records, enums, others,
            _type_query_hits
        )
    );
}

TypeDB::Iterator TypeDB::begin() const
{
    return Iterator( _type_list_head );
}
TypeDB::Iterator TypeDB::end() const
{
    return Iterator( nullptr );
}

} // namespace nc
