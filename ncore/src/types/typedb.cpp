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

types::TypeInfo* TypeDB::type_list_head = nullptr;
int TypeDB::type_query_hits             = 0;

// --------------------------------------------------------------------------------

TypeDB::TypeDB() = default;

void TypeDB::initialize()
{
    // Seed any ids not already cached. Do not overwrite: NSTRUCT_V/NCLASS/
    // ECS_COMPONENT always writes type_cache during static init and must beat
    // a plain gen RecordInfo for the same TypeId (list order between TUs is
    // unspecified).
    auto& cache = get_instance().type_cache;
    for (auto* c = type_list_head; c; c = c->next) {
        if (cache.find( c->name ) == cache.end()) {
            cache[c->name] = c;
            // enable this tracing once we figure out how to apply log level BEFORE TypeDB itself is inited.
            // see ConfFile for context.
            // NC_LOG_TRACE( "TypeDB: cached a statically registered type '{}'", c->name );
        }
    }

    // Apply provide_fields() ranges that arrived before their TypeId was
    // registered (gen static-init vs header TU order is unspecified).
    auto& pending = get_instance().pending_fields;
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

    // Resolve parent types
    for (auto* c = type_list_head; c; c = c->next) {
        if (!c->is_record())
            continue;
        auto* r            = static_cast<types::RecordInfo*>( c );
        r->resolved_parent = find_record( r->parent_name );
    }
}

void TypeDB::shutdown()
{
    get_instance().type_cache.clear();
    get_instance().pending_fields.clear();
}

void TypeDB::register_type( types::TypeInfo* p_info ) noexcept
{
    if (!p_info)
        return;
    p_info->next   = type_list_head;
    type_list_head = p_info;
}

const types::TypeInfo* TypeDB::find( StringView p_type_name ) noexcept
{
    if (p_type_name.empty())
        return nullptr;

    auto& map = get_instance().type_cache;
    auto it   = map.find( p_type_name );
    if (it != map.end()) {
        type_query_hits++;
        return it->second;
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

const types::TypeInfo& TypeDB::get( StringView p_type_name ) noexcept
{
    auto* p = find( p_type_name );
    NC_ASSERT_MSG( p != nullptr, std::format( "Type '{}' is not found in the types registry.", p_type_name ).c_str() );
    return *p;
}

bool TypeDB::contains( StringView name ) noexcept
{
    return get_instance().type_cache.contains( name );
}

void TypeDB::to_string( String& out, const void* instance, StringView p_type_name ) noexcept
{
    auto t = find( p_type_name );
    if (!t)
        out = "UnknownType";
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
    auto& instance = get_instance();

    // Prefer attaching to the current cache winner (ObjectClass or plain).
    auto it = instance.type_cache.find( p_type_name );
    if (it != instance.type_cache.end()) {
        if (auto* rec = dynamic_cast<types::RecordInfo*>( it->second ); rec && !rec->fields_begin) {
            rec->fields_begin = begin;
            rec->fields_end   = end;
            return;
        }
        // Winner already has fields (NPROPS or earlier provide_fields) — keep them.
        return;
    }

    // Not cached yet: walk the list in case a RecordInfo is linked but not cached.
    for (auto* c = type_list_head; c; c = c->next) {
        if (p_type_name.compare( c->name ) != 0)
            continue;
        if (auto* rec = dynamic_cast<types::RecordInfo*>( c ); rec && !rec->fields_begin) {
            rec->fields_begin                = begin;
            rec->fields_end                  = end;
            instance.type_cache[p_type_name] = rec;
            return;
        }
        return;
    }

    // Defer until register_type/initialize creates or caches the type.
    instance.pending_fields[p_type_name] = { begin, end };
}

} // namespace nc
