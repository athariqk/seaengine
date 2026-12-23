// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: truetype_font_compiler.cpp

#include <filesystem>
#include <fstream>
#include <system_error>

#include <ncore/runtime/resources/font.h>
#include <ncore/services/io/resource_header.h>
#include <ncore/utils/log.h>
#include <ncore_tools/resources/compiler_context.h>
#include <ncore_tools/resources/compilers/truetype_font_compiler.h>

namespace nc::tools {

NC_IMPLEMENT_CLASS( TrueTypeFontCompiler, IResourceCompiler )

StringView TrueTypeFontCompiler::get_resource_name() const
{
    return "Font";
}

ResourceTypeId TrueTypeFontCompiler::get_resource_type() const
{
    return Font::get_static_resource_type();
}

bool TrueTypeFontCompiler::is_handling_extension( StringView p_ext ) const
{
    if (p_ext.size() < 2)
        return false;

    String lower( p_ext );
    for (char& c : lower)
        c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    return lower == ".ttf" || lower == ".otf";
}

Error TrueTypeFontCompiler::compile_impl( const ResourceCompileContext& p_ctx ) const
{
    const PlatformPath& source = p_ctx.get_input_path();

    // Fonts are stored as an opaque TTF/OTF blob; the consumer (e.g. ImGui)
    // parses the table structure itself, so no glyph preprocessing happens here.
    std::error_code ec;
    const auto end_pos = std::filesystem::file_size( source, ec );
    if (ec || end_pos == 0) {
        NC_LOG_ERROR_C( log::IO, "Font file '{}' is missing or empty", source.string() );
        return Error::FAIL;
    }

    std::vector<char> bytes( static_cast<size_t>( end_pos ) );
    std::ifstream in( source, std::ios::binary );
    if (!in || !in.read( bytes.data(), static_cast<std::streamsize>( bytes.size() ) )) {
        NC_LOG_ERROR_C( log::IO, "Failed reading font file '{}'", source.string() );
        return Error::FAIL;
    }

    auto font = Ref<Font>::create();
    font->set_data( bytes.data(), bytes.size() );

    ResourceHeader header( font->get_version(), font->get_resource_type(), p_ctx.get_resource_hash() );
    p_ctx.get_descriptor()->get_install_dependencies( header.install_dependencies );

    return save_resource( font, p_ctx, header );
}

} // namespace nc::tools
