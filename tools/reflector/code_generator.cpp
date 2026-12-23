// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.

#include "code_generator.h"

#include <algorithm>
#include <filesystem>
#include <sstream>

namespace {

// A qualified_name is a display/registry-key string (e.g. "ns::Foo"). When
// emitting it as an actual C++ type reference in generated code, force
// global-scope resolution so it can't be shadowed by anything visible inside
// the generated file's `namespace nc { ... }` wrapper.
std::string qualify_for_cpp( const std::string& qualified_name )
{
    return qualified_name.empty() ? qualified_name : "::" + qualified_name;
}

// Turns a qualified name into a valid, collision-resistant C++ identifier
// fragment, for use in generated static-init variable names. Two classes
// named "Foo" in different namespaces must not produce the same identifier.
// Collapses consecutive underscores to avoid reserved identifiers.
std::string sanitize_identifier( const std::string& qualified_name )
{
    std::string id = qualified_name;
    std::replace( id.begin(), id.end(), ':', '_' );
    std::replace( id.begin(), id.end(), '<', '_' );
    std::replace( id.begin(), id.end(), '>', '_' );
    std::replace( id.begin(), id.end(), ' ', '_' );
    std::replace( id.begin(), id.end(), ',', '_' );
    std::replace( id.begin(), id.end(), '*', '_' );
    // Collapse consecutive underscores
    std::string result;
    bool last_was_underscore = false;
    for (char c : id) {
        if (c == '_') {
            if (!last_was_underscore) {
                result += c;
                last_was_underscore = true;
            }
        } else {
            result += c;
            last_was_underscore = false;
        }
    }
    return result;
}

std::string property_flags_expr( const ReflectedField& f )
{
    std::string flags = "::nc::types::PropertyFlags::SERIALIZABLE | ::nc::types::PropertyFlags::EDITABLE";
    if (f.hidden)
        flags += " | ::nc::types::PropertyFlags::HIDDEN";
    if (f.read_only)
        flags += " | ::nc::types::PropertyFlags::READ_ONLY";
    return flags;
}

std::string generate_field_ops( const ReflectedRecord& rec, const std::string& var_id )
{
    std::ostringstream oss;
    const std::string cpp_name = qualify_for_cpp( rec.qualified_name );

    for (const auto& f : rec.fields) {
        if (f.getter.empty())
            continue;

        const std::string id = var_id + "_" + f.name;

        // decltype(getter()) avoids spelling the field type here: type_name is
        // a registry key (e.g. "nc::String"), not always valid C++.
        if (!f.setter.empty()) {
            oss << "    static void nc_wr_" << id << "( void* o, const void* in )\n"
                << "    {\n"
                << "        using V = std::remove_cvref_t<decltype( static_cast<const " << cpp_name << "*>( o )->"
                << f.getter << "() )>;\n"
                << "        static_cast<" << cpp_name << "*>( o )->" << f.setter
                << "( *static_cast<const V*>( in ) );\n"
                << "    }\n";
        }

        oss << "    static const ::nc::types::FieldOps nc_ops_" << id << "{\n"
            << ( f.setter.empty() ? "        nullptr\n" : "        &nc_wr_" + id + "\n" ) << "    };\n\n";
    }

    return oss.str();
}

std::string generate_field_array( const ReflectedRecord& rec, const std::string& var_id )
{
    if (rec.fields.empty())
        return {};

    std::ostringstream oss;
    oss << "    static const ::nc::types::FieldInfo nc_fields_" << var_id << "[] = {\n";
    for (const auto& f : rec.fields) {
        oss << "        { \"" << f.name << "\",\n"
            << "          \"" << f.type_name << "\",\n"
            << "          " << f.field_size << ",\n"
            << "          " << f.field_offset << ",\n"
            << "          " << property_flags_expr( f ) << ",\n"
            << "          ::nc::types::Qualifier{";
        if (f.array_length > 0)
            oss << ".array_length = " << f.array_length;
        else if (f.pointer_count > 0) {
            oss << ".pointer_count = " << f.pointer_count;
            if (f.is_cstring)
                oss << ", .is_cstring = true";
        }
        oss << "}";
        if (!f.getter.empty())
            oss << ",\n          &nc_ops_" << var_id << "_" << f.name;
        oss << " },\n";
    }
    oss << "    };\n";
    return oss.str();
}

std::string generate_record_code( const ReflectedRecord& rec )
{
    std::ostringstream oss;

    std::string cpp_name = qualify_for_cpp( rec.qualified_name );
    std::string var_id   = sanitize_identifier( rec.qualified_name );
    uint64_t type_hash   = compute_type_id_hash( rec.qualified_name );

    // Headers are lookup-only. This TU constructs the TypeInfo (Esoterica-style).
    const bool object_class = rec.is_ecs_component || rec.has_nstruct_v || !rec.parent_name.empty();

    oss << generate_field_ops( rec, var_id );
    oss << generate_field_array( rec, var_id );

    if (object_class) {
        oss << "    static ::nc::types::ObjectClass<" << cpp_name << "> nc_info_" << var_id << "(\n"
            << "        \"" << rec.qualified_name << "\",\n"
            << "        ::nc::types::TypeId{" << type_hash << "ULL},\n"
            << "        sizeof(" << cpp_name << "), alignof(" << cpp_name << ")\n"
            << "    );\n";
    } else {
        oss << "    static ::nc::types::RecordInfo nc_info_" << var_id << "(\n"
            << "        \"" << rec.qualified_name << "\",\n"
            << "        ::nc::types::TypeId{" << type_hash << "ULL},\n"
            << "        " << rec.record_size << ", " << rec.record_alignment << "\n"
            << "    );\n";
    }

    oss << "    static const bool nc_reg_" << var_id << " = []() -> bool {\n";
    if (!rec.parent_name.empty())
        oss << "        nc_info_" << var_id << ".parent_name = \"" << rec.parent_name << "\";\n";
    if (!rec.fields.empty()) {
        oss << "        nc_info_" << var_id << ".fields_begin = nc_fields_" << var_id << ";\n"
            << "        nc_info_" << var_id << ".fields_end = nc_fields_" << var_id << " + " << rec.fields.size()
            << ";\n";
    }
    oss << "        ::nc::TypeDB::get()->register_type( &nc_info_" << var_id << " );\n"
        << "        return true;\n"
        << "    }();\n";
    return oss.str();
}

} // anonymous namespace

// Convert a source file path to a relative include path.
// E.g., "D:/dev/eons/ncore/include/ncore/runtime/components/material.h"
//       -> "<ncore/runtime/components/material.h>"
// E.g., "D:/dev/eons/ncore/src/runtime/scene_plugins.h"
//       -> "<runtime/scene_plugins.h>"  (ncore/src is on the include path)
std::string source_to_include_path( const std::string& source_path )
{
    namespace fs         = std::filesystem;
    fs::path p           = source_path;
    std::string path_str = p.generic_string();

    // Find the "include/" prefix and extract the relative path after it
    std::string include_marker = "include/";
    auto pos                   = path_str.find( include_marker );
    if (pos != std::string::npos) {
        return "<" + path_str.substr( pos + include_marker.length() ) + ">";
    }

    // Private header: path relative to ncore/src/ (which ncore adds as an
    // include directory for its own sources, including reflection_impl.cpp).
    std::string src_marker = "src/";
    pos                    = path_str.rfind( src_marker );
    if (pos != std::string::npos) {
        return "<" + path_str.substr( pos + src_marker.length() ) + ">";
    }

    // Fallback: just use the filename
    return "<" + p.filename().string() + ">";
}

std::string generate_reflection_header(
    const ReflectionResult& result, const std::string& source_path, const std::string& guard_macro
)
{
    std::ostringstream oss;

    // ObjectClass<T> and dependent types (VectorClass, RefClass) need the
    // complete C++ type — pull in the source header.
    bool needs_source_header = !result.dep_types.empty();
    for (const auto& rec : result.records) {
        if (rec.is_ecs_component || rec.has_nstruct_v || !rec.parent_name.empty()) {
            needs_source_header = true;
            break;
        }
        // Accessor thunks spell the owning class and call its methods.
        for (const auto& f : rec.fields) {
            if (!f.getter.empty()) {
                needs_source_header = true;
                break;
            }
        }
        if (needs_source_header)
            break;
    }

    oss << "// <auto-generated>\n"
        << "// DO NOT EDIT!\n"
        << "// Source: " << source_path << "\n\n"
        << "#pragma once\n\n"
        << "#ifndef " << guard_macro << "\n"
        << "#define " << guard_macro << "\n\n"
        << "#include <ncore/types/typedb.h>\n\n"
        << "#include <ncore/types/classinfo.h>\n\n"
        << "#include <cstddef>\n"
        << "#include <type_traits>\n\n";

    if (needs_source_header) {
        oss << "#include <ncore/object/object_info.h>\n";
        oss << "#include " << source_to_include_path( source_path ) << "\n\n";
    }

    oss << "namespace nc {\n\n";

    // Dependent type registrations.
    // The static variable name must be unique per generated header because
    // every header is eventually #included into the same translation unit.
    if (!result.dep_types.empty()) {
        oss << "// --- Dependent type registrations ---\n"
            << "namespace {\n";
        for (const auto& dep : result.dep_types) {
            // Unique per generated header: all .gen.h files land in one TU.
            std::string dep_id = sanitize_identifier( guard_macro ) + "_" + sanitize_identifier( dep.type_key );
            oss << "    static const bool nc_reg_dep_" << dep_id << " = []() -> bool {\n"
                << "        (void)(+[]() -> ::nc::types::TypeInfo* {\n"
                << dep.registration_code << "\n"
                << "        })();\n"
                << "        return true;\n"
                << "    }();\n\n";
        }
        oss << "} // anonymous namespace\n\n";
    }

    // Record registrations — static TypeInfo in this TU, register_type at CRT.
    for (const auto& rec : result.records) {
        oss << "// --- " << rec.qualified_name << " ---\n"
            << "namespace {\n"
            << generate_record_code( rec ) << "} // anonymous namespace\n\n";
    }

    oss << "} // namespace nc\n\n"
        << "#endif // " << guard_macro << "\n";

    return oss.str();
}

std::string generate_reflection_impl( const std::vector<std::string>& relative_header_paths )
{
    std::ostringstream oss;

    oss << "// <auto-generated>\n"
        << "// DO NOT EDIT!\n\n";

    for (const auto& rel : relative_header_paths) {
        // Use quotes so the include is relative to the location of this .cpp
        // (or to the include path that contains the generated/ tree).
        oss << "#include \"" << rel << "\"\n";
    }

    oss << "\n";
    return oss.str();
}
