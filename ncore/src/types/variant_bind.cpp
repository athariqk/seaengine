// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: variant_bind.cpp

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <utility>

#include <ncore/types/variant_bind.h>
#include <ncore/utils/log.h>

namespace nc::types {

namespace {

String copy_view( StringView p_value )
{
    String out;
    if (!p_value.empty())
        out.assign( p_value.data(), p_value.size() );
    return out;
}

String join_path( StringView p_parent, StringView p_child )
{
    String out;
    out.reserve( p_parent.size() + p_child.size() + 1 );
    if (!p_parent.empty())
        out.append( p_parent.data(), p_parent.size() );
    if (!out.empty())
        out.push_back( '.' );
    if (!p_child.empty())
        out.append( p_child.data(), p_child.size() );
    return out;
}

String array_path( StringView p_parent, size_t p_index )
{
    String out;
    if (!p_parent.empty())
        out.append( p_parent.data(), p_parent.size() );
    out.push_back( '[' );

    char buffer[32];
    const auto result = std::to_chars( buffer, buffer + sizeof( buffer ), p_index );
    out.append( buffer, static_cast<size_t>( result.ptr - buffer ) );

    out.push_back( ']' );
    return out;
}

void warn_wrong_type(
    StringView p_path, StringView p_expected, Var::Type p_actual, bool p_strict, BindDiagnostics& p_diag
)
{
    if (p_actual == Var::Type::NIL)
        return;

    String message = "expected ";
    message.append( p_expected.data(), p_expected.size() );
    message += ", got ";
    const StringView actual = Var::type_name( p_actual );
    message.append( actual.data(), actual.size() );
    if (p_strict)
        p_diag.error( p_path, message );
    else
        p_diag.warn( p_path, message );
}

template<typename Fn>
void for_each_field( const RecordInfo* p_type, Fn&& p_fn )
{
    if (!p_type)
        return;
    if (const auto* parent = p_type->get_parent())
        for_each_field( parent, p_fn );
    for (const auto& field : p_type->fields())
        p_fn( field );
}

// A record that can be written as a positional array: every field is a
// primitive or an enum, with no arrays, pointers or nested records.
bool is_numeric_tuple( const RecordInfo* p_type, size_t& p_count )
{
    p_count = 0;
    if (!p_type)
        return false;

    bool ok = true;
    for_each_field( p_type, [&]( const FieldInfo& p_field ) {
        if (!ok)
            return;

        const auto& qualifier = p_field.qualifier;
        const auto* type      = p_field.get_type();
        if (!type || qualifier.is_array() || qualifier.is_pointer() || !( type->is_primitive() || type->is_enum() ))
            ok = false;
        else
            ++p_count;
    } );
    return ok && p_count > 0;
}

// A record whose fields can be read from a positional array. Strings are
// allowed here (unlike is_numeric_tuple) so hand-authored arrays can target
// any flat record, but writing still prefers the object form for those.
bool is_flat_record( const RecordInfo* p_type, size_t& p_count )
{
    p_count = 0;
    if (!p_type)
        return false;

    bool ok = true;
    for_each_field( p_type, [&]( const FieldInfo& p_field ) {
        if (!ok)
            return;

        const auto& qualifier = p_field.qualifier;
        const auto* type      = p_field.get_type();
        if (!type || qualifier.is_array() || qualifier.is_pointer())
            ok = false;
        else if (!( type->is_primitive() || type->is_enum() || type->is_string() ))
            ok = false;
        else
            ++p_count;
    } );
    return ok && p_count > 0;
}

bool has_new_error( const BindDiagnostics& p_diag, size_t p_start ) noexcept
{
    for (size_t i = p_start; i < p_diag.entries.size(); ++i) {
        if (p_diag.entries[i].severity == BindSeverity::ERROR)
            return true;
    }
    return false;
}

// Writes one scalar slot. Handles enums, primitive coercion and bools.
bool write_scalar(
    const Var& p_value, const TypeInfo* p_type, void* p_instance, StringView p_path, bool p_strict,
    BindDiagnostics& p_diag
)
{
    if (!p_type || !p_instance)
        return false;

    if (p_type->is_enum()) {
        auto* enum_type = static_cast<const EnumInfo*>( p_type );

        if (p_value.is_number()) {
            enum_type->set_value( p_instance, nc::detail::clamp_cast<int64_t>( p_value.as_number() ) );
            return true;
        }
        if (p_value.is_string()) {
            int64_t raw = 0;
            if (enum_type->try_get_value( p_value.as_string(), raw )) {
                enum_type->set_value( p_instance, raw );
                return true;
            }
            if (p_strict)
                p_diag.error( p_path, "unknown enumerator" );
            else
                p_diag.warn( p_path, "unknown enumerator" );
            return false;
        }

        warn_wrong_type( p_path, "enum number or name", p_value.type(), p_strict, p_diag );
        return false;
    }

    if (!p_type->is_primitive()) {
        warn_wrong_type( p_path, "scalar", p_value.type(), p_strict, p_diag );
        return false;
    }

    if (p_value.is_bool()) {
        TypedVar source( p_value.as_bool() );
        return coerce_value( TypedPtr{ p_type, p_instance }, 1, source.view(), 1 );
    }
    if (p_value.is_number()) {
        TypedVar source( p_value.as_number() );
        return coerce_value( TypedPtr{ p_type, p_instance }, 1, source.view(), 1 );
    }

    warn_wrong_type( p_path, p_type->kind == TypeKind::BOOL ? "bool" : "number", p_value.type(), p_strict, p_diag );
    return false;
}

// ===========================================================================
// Reader: Var -> reflected value
// ===========================================================================

class VariantReader final : public RecordVisitor {
public:
    VariantReader( const Var& p_root, StringView p_path, const BindOptions& p_options, BindDiagnostics& p_diag ) :
        _options( p_options ),
        _diag( p_diag )
    {
        Level root;
        root.kind = LevelKind::OBJECT;
        root.node = &p_root;
        root.path = copy_view( p_path );
        root.seen.resize( p_root.member_count(), 0 );
        _levels.push_back( std::move( root ) );
    }

    bool failed() const noexcept override
    {
        return _diag.failed();
    }

    bool writes_values() const noexcept override
    {
        return true;
    }

    void finish()
    {
        if (!_levels.empty() && _levels.front().kind == LevelKind::OBJECT)
            report_unknown_( _levels.front() );
    }

    void class_begin( const RecordInfo*, int ) override {}
    void class_end( const RecordInfo*, int ) override {}

    void class_member( const FieldInfo* p_field, int ) override
    {
        clear_pending_();

        if (_levels.empty())
            return;

        Level& level = _levels.back();
        if (level.kind == LevelKind::OBJECT && level.node) {
            const size_t count = level.node->member_count();
            for (size_t i = 0; i < count; ++i) {
                if (level.node->member_name( i ) != p_field->name)
                    continue;

                level.seen[i] = 1;
                if (p_field->qualifier.is_pointer()) {
                    // Raw pointers are identity/ownership, not document values.
                    // Mark the key as known so it is not reported, but leave the
                    // visited value unconsumed so the visit below is a no-op.
                    problem_( join_path( level.path, p_field->name ), "pointer fields are not bound from documents" );
                    return;
                }
                set_pending_( level.node->member_value( i ), join_path( level.path, p_field->name ) );
                return;
            }
            _pending_path = join_path( level.path, p_field->name );
            return;
        }

        if (level.kind == LevelKind::POSITIONAL && level.node) {
            const size_t index = level.index++;
            if (index < level.node->size())
                set_pending_( level.node->at( index ), array_path( level.path, index ) );
            else
                _pending_path = array_path( level.path, index );
        }
    }

    void record_begin( const RecordInfo* p_type, int ) override
    {
        const Var* value = take_pending_();
        if (!value) {
            push_skip_();
            return;
        }

        if (value->is_object()) {
            Level level;
            level.kind = LevelKind::OBJECT;
            level.node = value;
            level.path = _pending_path;
            level.seen.resize( value->member_count(), 0 );
            _levels.push_back( std::move( level ) );
            return;
        }

        size_t field_count = 0;
        if (value->is_array() && is_flat_record( p_type, field_count )) {
            Level level;
            level.kind = LevelKind::POSITIONAL;
            level.node = value;
            level.path = _pending_path;
            _levels.push_back( std::move( level ) );
            return;
        }

        warn_wrong_type( _pending_path, "object or array", value->type(), _options.strict_values, _diag );
        push_skip_();
    }

    void record_end( const RecordInfo*, int ) override
    {
        close_level_( true );
    }

    void
    array_begin( const TypeInfo*, const RecordInfo* p_container_type, void* p_container, int, int p_length ) override
    {
        const Var* value = take_pending_();
        if (!value) {
            push_skip_();
            return;
        }
        if (!value->is_array()) {
            warn_wrong_type( _pending_path, "array", value->type(), _options.strict_values, _diag );
            push_skip_();
            return;
        }

        const size_t count = value->size();
        if (p_container_type && p_container_type->kind == TypeKind::VECTOR) {
            p_container_type->resize( p_container, count );
        } else if (count < static_cast<size_t>( p_length )) {
            problem_( _pending_path, "array has fewer elements than the field" );
        }

        Level level;
        level.kind = LevelKind::ARRAY;
        level.node = value;
        level.path = _pending_path;
        _levels.push_back( std::move( level ) );
    }

    void array_end( const TypeInfo*, int ) override
    {
        close_level_( true );
    }

    void array_element( const TypeInfo*, int, int p_elem ) override
    {
        clear_pending_();

        if (_levels.empty())
            return;

        Level& level = _levels.back();
        if (level.kind != LevelKind::ARRAY || !level.node)
            return;

        const size_t index = static_cast<size_t>( std::max( p_elem, 0 ) );
        if (index < level.node->size())
            set_pending_( level.node->at( index ), array_path( level.path, index ) );
        else
            _pending_path = array_path( level.path, index );
    }

    void primitive( const TypeInfo* p_type, void* p_instance ) override
    {
        const Var* value = take_pending_();
        if (!value || !p_instance)
            return;
        write_scalar( *value, p_type, p_instance, _pending_path, _options.strict_values, _diag );
    }

    void primitive_array( const TypeInfo* p_element_type, void* p_data, size_t p_count ) override
    {
        const Var* value = take_pending_();
        if (!value || !p_data || !p_element_type)
            return;
        if (!value->is_array()) {
            warn_wrong_type( _pending_path, "array", value->type(), _options.strict_values, _diag );
            return;
        }

        if (value->size() != p_count)
            problem_( _pending_path, "array length does not match the field" );

        const size_t count = std::min( value->size(), p_count );
        for (size_t i = 0; i < count; ++i) {
            write_scalar(
                *value->at( i ), p_element_type, static_cast<std::byte*>( p_data ) + i * p_element_type->size,
                array_path( _pending_path, i ), _options.strict_values, _diag
            );
        }
    }

    void string( const TypeInfo*, void* p_instance ) override
    {
        const Var* value = take_pending_();
        if (!value || !p_instance)
            return;
        if (!value->is_string()) {
            warn_wrong_type( _pending_path, "string", value->type(), _options.strict_values, _diag );
            return;
        }

        auto* text         = static_cast<String*>( p_instance );
        const StringView v = value->as_string();
        text->clear();
        if (!v.empty())
            text->assign( v.data(), v.size() );
    }

    void reference( const RecordInfo*, void* ) override
    {
        // Ref<T> handles are runtime object graphs, not document values. The
        // value is consumed so it does not leak into the next field, but the
        // slot is left untouched (a missing/`null` handle never resets it).
        ( void ) take_pending_();
    }

private:
    enum class LevelKind {
        OBJECT,
        ARRAY,
        POSITIONAL,
        SKIP,
    };

    struct Level {
        LevelKind kind  = LevelKind::SKIP;
        const Var* node = nullptr;
        size_t index    = 0;
        DynamicArray<uint8_t> seen;
        String path;
    };

    void set_pending_( const Var* p_value, String&& p_path )
    {
        _pending      = p_value;
        _pending_path = std::move( p_path );
    }

    const Var* take_pending_()
    {
        const Var* value = _pending;
        _pending         = nullptr;
        return value;
    }

    void clear_pending_()
    {
        _pending = nullptr;
    }

    void push_skip_()
    {
        Level level;
        level.kind = LevelKind::SKIP;
        _levels.push_back( std::move( level ) );
    }

    // Value-level problems follow strict_values; unknown members follow
    // strict_unknown. Keeping them separate lets text deserialization reject
    // bad values while still tolerating extra members.
    void problem_( StringView p_path, StringView p_message )
    {
        if (_options.strict_values)
            _diag.error( p_path, p_message );
        else
            _diag.warn( p_path, p_message );
    }

    void close_level_( bool p_report_unknown )
    {
        if (_levels.size() <= 1) // the seeded root object is never popped
            return;

        if (p_report_unknown && _levels.back().kind == LevelKind::OBJECT)
            report_unknown_( _levels.back() );

        _levels.pop_back();
    }

    void report_unknown_( const Level& p_level )
    {
        if (!p_level.node)
            return;

        const size_t count = p_level.node->member_count();
        for (size_t i = 0; i < count; ++i) {
            if (i < p_level.seen.size() && p_level.seen[i])
                continue;

            const StringView name = p_level.node->member_name( i );
            if (!name.empty() && name.front() == '$')
                continue; // `$type` and friends are reserved tags

            const String path = join_path( p_level.path, name );
            if (_options.strict_unknown)
                _diag.error( path, "unknown field" );
            else
                _diag.warn( path, "unknown field" );
        }
    }

private:
    DynamicArray<Level> _levels;
    BindOptions _options;
    BindDiagnostics& _diag;
    const Var* _pending = nullptr;
    String _pending_path;
};

// ===========================================================================
// Writer: reflected value -> Var
// ===========================================================================

class VariantWriter final : public RecordVisitor {
public:
    void begin_root( StringView p_type_tag = {} )
    {
        WriteLevel level;
        level.is_object = true;
        level.node      = Var::object();
        if (!p_type_tag.empty())
            level.node.set_member( "$type", Var( p_type_tag ) );
        _levels.push_back( std::move( level ) );
    }

    Var take_root()
    {
        if (_levels.size() != 1)
            return Var();

        Var root = std::move( _levels.front().node );
        _levels.clear();
        return root;
    }

    void class_begin( const RecordInfo*, int ) override {}
    void class_end( const RecordInfo*, int ) override {}

    void class_member( const FieldInfo* p_field, int ) override
    {
        if (_levels.empty())
            return;

        WriteLevel& level = _levels.back();
        if (!level.is_object)
            return; // positional record: fields append in declaration order

        if (p_field->qualifier.is_pointer()) {
            // Pointers and handles have no document representation; drop the
            // value that the visit produces for this field.
            level.has_pending = false;
            return;
        }

        level.pending     = copy_view( p_field->name );
        level.has_pending = true;
    }

    void record_begin( const RecordInfo* p_type, int ) override
    {
        size_t tuple_count = 0;
        open_( !is_numeric_tuple( p_type, tuple_count ) );
    }

    void record_end( const RecordInfo*, int ) override
    {
        close_();
    }

    void array_begin( const TypeInfo*, const RecordInfo*, void*, int, int ) override
    {
        open_( false );
    }

    void array_end( const TypeInfo*, int ) override
    {
        close_();
    }

    void array_element( const TypeInfo*, int, int ) override {}

    void primitive( const TypeInfo* p_type, void* p_instance ) override
    {
        add_( make_scalar_( p_type, p_instance ) );
    }

    void primitive_array( const TypeInfo* p_element_type, void* p_data, size_t p_count ) override
    {
        if (!p_element_type || !p_data)
            return;

        const auto* base = static_cast<const std::byte*>( p_data );
        for (size_t i = 0; i < p_count; ++i)
            add_( make_scalar_(
                p_element_type, const_cast<void*>( static_cast<const void*>( base + i * p_element_type->size ) )
            ) );
    }

    void string( const TypeInfo*, void* p_instance ) override
    {
        if (!p_instance)
            add_( Var() );
        else
            add_( Var( *static_cast<const String*>( p_instance ) ) );
    }

    void reference( const RecordInfo*, void* ) override
    {
        // Ref<T> handles are skipped: they are runtime resources with no
        // generic path representation. A resource codec can opt in later.
        if (!_levels.empty())
            _levels.back().has_pending = false;
    }

private:
    struct WriteLevel {
        Var node;
        String pending;
        bool is_object   = false;
        bool has_pending = false;
    };

    Var make_scalar_( const TypeInfo* p_type, const void* p_instance )
    {
        if (!p_type || !p_instance)
            return Var();

        if (p_type->is_enum()) {
            auto* enum_type       = static_cast<const EnumInfo*>( p_type );
            const StringView name = enum_type->get_name( p_instance );
            if (!name.empty())
                return Var( name );
            return Var( static_cast<double>( enum_type->get_value( p_instance ) ) );
        }

        if (p_type->kind == TypeKind::BOOL)
            return Var( *static_cast<const bool*>( p_instance ) );

        double value = 0.0;
        if (!nc::detail::read_numeric( p_type, p_instance, value ))
            return Var();
        return Var( value );
    }

    void add_( Var p_value )
    {
        if (_levels.empty())
            return;

        WriteLevel& level = _levels.back();
        if (level.is_object) {
            if (level.has_pending) {
                level.node.set_member( level.pending, std::move( p_value ) );
                level.has_pending = false;
            }
            return;
        }

        level.node.push( std::move( p_value ) );
    }

    void open_( bool p_object )
    {
        WriteLevel level;
        level.is_object = p_object;
        level.node      = p_object ? Var::object() : Var::array();
        _levels.push_back( std::move( level ) );
    }

    void close_()
    {
        if (_levels.size() <= 1) // the seeded root object is never closed
            return;

        Var value = std::move( _levels.back().node );
        _levels.pop_back();
        add_( std::move( value ) );
    }

private:
    DynamicArray<WriteLevel> _levels;
};

} // namespace

// ===========================================================================
// BindDiagnostics
// ===========================================================================

bool BindDiagnostics::failed() const noexcept
{
    for (const auto& entry : entries) {
        if (entry.severity == BindSeverity::ERROR)
            return true;
    }
    return false;
}

void BindDiagnostics::warn( StringView p_path, StringView p_message )
{
    BindDiagnostic diagnostic;
    diagnostic.severity = BindSeverity::WARNING;
    diagnostic.path     = copy_view( p_path );
    diagnostic.message  = copy_view( p_message );
    NC_LOG_WARN_C( log::IO, "Document '{}': {}", p_path, p_message );
    entries.push_back( std::move( diagnostic ) );
}

void BindDiagnostics::error( StringView p_path, StringView p_message )
{
    BindDiagnostic diagnostic;
    diagnostic.severity = BindSeverity::ERROR;
    diagnostic.path     = copy_view( p_path );
    diagnostic.message  = copy_view( p_message );
    NC_LOG_ERROR_C( log::IO, "Document '{}': {}", p_path, p_message );
    entries.push_back( std::move( diagnostic ) );
}

// ===========================================================================
// Entry points
// ===========================================================================

bool read_instance( const Var& p_node, TypedPtr p_record, const BindOptions& p_options, BindDiagnostics* p_diag )
{
    BindDiagnostics local;
    BindDiagnostics& diag = p_diag ? *p_diag : local;

    if (!p_record || !p_record.get_type() || !p_record.get_type()->is_record()) {
        diag.error( {}, "destination type is not a reflected record" );
        return false;
    }
    if (!p_record.get_ptr()) {
        diag.error( copy_view( p_record.get_type()->name ), "destination instance is null" );
        return false;
    }
    if (!p_node.is_object()) {
        diag.error( {}, "document node is not an object" );
        return false;
    }

    // Reads use the declared record type: binding a derived record into
    // base-sized _storage would write past the instance.
    auto type = static_cast<const RecordInfo*>( p_record.get_type() );

    const size_t start = diag.entries.size();

    TypedVar temporary;
    if (p_options.keep_existing)
        temporary = TypedVar( p_record );
    else
        temporary = TypedVar::default_of( type );

    if (!temporary) {
        diag.error( copy_view( type->name ), "destination type cannot be default-constructed" );
        return false;
    }

    VariantReader reader( p_node, {}, p_options, diag );
    type->visit( temporary.element_ptr( 0 ), &reader, static_cast<PropertyFlags>( 0xFFFF ), 0 );
    reader.finish();

    if (has_new_error( diag, start ))
        return false;

    type->replace( temporary.element_ptr( 0 ), p_record.get_ptr() );
    return true;
}

bool read_record( const Var& p_root, TypedPtr p_record, const BindOptions& p_options, BindDiagnostics* p_diag )
{
    BindDiagnostics local;
    BindDiagnostics& diag = p_diag ? *p_diag : local;

    if (!p_record || !p_record.get_type() || !p_record.get_type()->is_record()) {
        diag.error( {}, "destination type is not a reflected record" );
        return false;
    }
    if (!p_record.get_ptr()) {
        diag.error( copy_view( p_record.get_type()->name ), "destination instance is null" );
        return false;
    }

    auto type = static_cast<const RecordInfo*>( p_record.get_type() );

    const String section = get_base_type_name( type->name );
    const Var* node      = p_root.member( section );
    if (!node) {
        if (p_options.warn_missing)
            diag.warn( section, "section not found; keeping defaults" );
        return true;
    }
    if (!node->is_object()) {
        diag.warn( section, "section is not an object; keeping defaults" );
        return true;
    }

    return read_instance( *node, p_record, p_options, &diag );
}

bool write_instance( Var& p_out, ConstTypedPtr p_record, const RecordWriteOptions& p_options, BindDiagnostics* p_diag )
{
    BindDiagnostics local;
    BindDiagnostics& diag = p_diag ? *p_diag : local;

    if (!p_record.get_type() || !p_record.get_type()->is_record()) {
        diag.error( {}, "source type is not a reflected record" );
        return false;
    }
    if (!p_record.get_ptr()) {
        diag.error( copy_view( p_record.get_type()->name ), "source instance is null" );
        return false;
    }

    auto type = static_cast<const RecordInfo*>( p_record.get_type() );

    VariantWriter writer;
    writer.begin_root( p_options.emit_type ? StringView( type->name ) : StringView() );
    type->visit( const_cast<void*>( p_record.get_ptr() ), &writer, static_cast<PropertyFlags>( 0xFFFF ), 0 );

    p_out = writer.take_root();
    return true;
}

bool write_record( Var& p_root, ConstTypedPtr p_record, BindDiagnostics* p_diag )
{
    BindDiagnostics local;
    BindDiagnostics& diag = p_diag ? *p_diag : local;

    if (!p_record.get_type() || !p_record.get_type()->is_record()) {
        diag.error( {}, "source type is not a reflected record" );
        return false;
    }
    if (!p_record.get_ptr()) {
        diag.error( copy_view( p_record.get_type()->name ), "source instance is null" );
        return false;
    }

    auto type = static_cast<const RecordInfo*>( p_record.get_type() );

    const String section = get_base_type_name( type->name );

    Var body;
    if (!write_instance( body, p_record, {}, &diag ))
        return false;

    p_root.set_member( section, std::move( body ) );
    return true;
}

} // namespace nc::types
