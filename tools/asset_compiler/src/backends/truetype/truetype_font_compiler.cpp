#include "truetype_font_compiler.h"

#include <fstream>

#include <ncore/runtime/resources/font.h>
#include <ncore/utils/log.h>

namespace nc {

NC_IMPLEMENT_CLASS( TrueTypeFontCompiler, IAssetFormatCompiler )

StringView TrueTypeFontCompiler::get_format_name() const
{
    return "Font";
}

bool TrueTypeFontCompiler::is_handling_extension( StringView ext ) const
{
    return ext == ".ttf" || ext == ".otf";
}

Error TrueTypeFontCompiler::compile( const FileSystemPath& p_input, Ref<IResource>& p_out, AssetImportContext ctx )
{
    ( void ) ctx;

    // Fonts are stored as an opaque TTF/OTF blob; the consumer (e.g. ImGui)
    // parses the table structure itself, so no glyph preprocessing happens here.
    std::ifstream in( p_input, std::ios::binary | std::ios::ate );
    if (!in) {
        NC_LOG_ERROR_C( log::IO, "Failed opening font file '{}'", p_input.string() );
        return Error::FAIL;
    }

    auto end_pos = in.tellg();
    auto size    = static_cast<size_t>( static_cast<std::streamoff>( end_pos ) );
    if (size == 0) {
        NC_LOG_ERROR_C( log::IO, "Font file '{}' is empty", p_input.string() );
        return Error::FAIL;
    }

    Blob bytes( size );
    in.seekg( 0, std::ios::beg );
    if (!in.read( reinterpret_cast<char*>( bytes.data() ), static_cast<std::streamsize>( size ) )) {
        NC_LOG_ERROR_C( log::IO, "Failed reading font file '{}'", p_input.string() );
        return Error::FAIL;
    }

    auto result = Ref<Font>::create();
    result->set_data( bytes.data(), size );
    p_out = result;
    return Error::OK;
}

} // namespace nc
