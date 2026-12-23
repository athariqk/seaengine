// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: text_serialization.cpp

#include <charconv>

#include <ncore/services/io/text_serialization.h>
#include <ncore/types/types.h>
#include <ncore/types/variant_bind.h>
#include <ncore/types/variant_parser.h>

namespace nc::serial {

namespace {

void set_error( String& p_error, StringView p_message, int p_line = 0 )
{
    p_error.clear();
    if (!p_message.empty())
        p_error.append( p_message.data(), p_message.size() );

    if (p_line > 0) {
        p_error += " (line ";
        char buffer[16];
        const auto result = std::to_chars( buffer, buffer + sizeof( buffer ), p_line );
        p_error.append( buffer, static_cast<size_t>( result.ptr - buffer ) );
        p_error.push_back( ')' );
    }
}

void set_bind_error( String& p_error, const types::BindDiagnostics& p_diagnostics )
{
    p_error.clear();
    for (const auto& entry : p_diagnostics.entries) {
        if (entry.severity != types::BindSeverity::ERROR)
            continue;

        if (!entry.path.empty()) {
            p_error.append( entry.path.data(), entry.path.size() );
            p_error.append( ": ", 2 );
        }
        p_error.append( entry.message.data(), entry.message.size() );
        return;
    }
}

bool type_tag_matches( const Var& p_root, const types::RecordInfo& p_type )
{
    const Var* tag = p_root.member( "$type" );
    if (!tag)
        return true;
    if (!tag->is_string())
        return false;

    const StringView value = tag->as_string();
    if (value == StringView( p_type.name ))
        return true;

    const String base = types::get_base_type_name( p_type.name );
    return value == StringView( base.data(), base.size() );
}

} // namespace

Error serialize_text(
    const types::RecordInfo& p_type, const void* p_instance, String& p_out, const TextSerializeOptions& p_options
)
{
    if (!p_instance)
        return Error::ERR_INVALID_PARAMETER;

    // Serialize the concrete record when the instance carries a dynamic type.
    const types::RecordInfo* type = p_type.dynamic_record( p_instance );
    if (!type)
        type = &p_type;

    types::RecordWriteOptions bind_options;
    bind_options.emit_type = p_options.emit_type;

    types::BindDiagnostics diagnostics;
    Var document;
    if (!types::write_instance( document, ConstTypedPtr( type, p_instance ), bind_options, &diagnostics ))
        return Error::ERR_INVALID_PARAMETER;

    WriteOptions write;
    write.indent_width    = p_options.indent_width;
    write.pretty          = p_options.pretty;
    write.equal_sign      = false;
    write.quote_keys      = true;
    write.implicit_root   = false;
    write.null_non_finite = true;

    p_out = write_var( document, write );
    return Error::OK;
}

Error deserialize_text( StringView p_text, const types::RecordInfo& p_type, void* p_instance, String* p_error )
{
    auto fail = [&]( StringView p_message ) {
        if (p_error)
            set_error( *p_error, p_message );
        return Error::ERR_INVALID_PARAMETER;
    };

    if (!p_instance)
        return fail( "destination instance is null" );

    ParseDiagnostics parse;
    Var document;
    if (!parse_var( p_text, document, &parse )) {
        if (p_error)
            set_error( *p_error, parse.message, parse.line );
        return Error::ERR_INVALID_PARAMETER;
    }

    if (!document.is_object())
        return fail( "root must be an object" );

    const Var* tag = document.member( "$type" );
    if (tag) {
        if (!tag->is_string())
            return fail( "$type must be a string" );
        if (!type_tag_matches( document, p_type ))
            return fail( "$type does not match the target record" );
    }

    types::BindOptions options;
    options.strict_values = true;
    options.keep_existing = true;

    types::BindDiagnostics diagnostics;
    if (!types::read_instance( document, TypedPtr( &p_type, p_instance ), options, &diagnostics )) {
        if (p_error)
            set_bind_error( *p_error, diagnostics );
        return Error::ERR_INVALID_PARAMETER;
    }

    return Error::OK;
}

} // namespace nc::serial
