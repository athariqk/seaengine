// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: pack_manifest.cpp

#include <cctype>
#include <filesystem>
#include <fstream>

#include <ncore/runtime/io/pack_manifest.h>
#include <ncore/utils/log.h>

namespace nc {

namespace {

StringView trim_impl( StringView sv )
{
    while (!sv.empty() && std::isspace( static_cast<unsigned char>( sv.front() ) ))
        sv.remove_prefix( 1 );
    while (!sv.empty() && std::isspace( static_cast<unsigned char>( sv.back() ) ))
        sv.remove_suffix( 1 );
    return sv;
}

String with_pak_suffix( StringView p_name )
{
    String s( p_name );
    if (!s.ends_with( ".pak" ))
        s += ".pak";
    return s;
}

} // namespace

StringView PackManifest::trim( StringView sv ) const
{
    return trim_impl( sv );
}

bool PackManifest::is_comment( StringView sv ) const
{
    sv = trim_impl( sv );
    return !sv.empty() && sv.front() == '#';
}

bool PackManifest::is_valid_name( StringView sv ) const
{
    sv = trim_impl( sv );
    if (sv.empty())
        return false;
    if (sv.find( ".." ) != StringView::npos)
        return false;
    if (sv.front() == '/' || sv.front() == '\\')
        return false;
    return true;
}

Error PackManifest::open_pack( const FileSystemPath& p_pak_path )
{
    Ref<ResourcePack> pack;
    Error err = ResourcePack::open( p_pak_path, pack );
    if (NC_FAILED( err ))
        return err;
    packages.push_back( pack );
    return Error::OK;
}

Error PackManifest::parse( const FileSystemPath& p_filepath )
{
    packages.clear();

    std::error_code ec;
    if (!std::filesystem::exists( p_filepath, ec ))
        return Error::ERR_FILE_NOT_FOUND;

    std::ifstream mf( p_filepath, std::ios::binary );
    if (!mf)
        return Error::ERR_FILE_CANT_READ;

    mf.seekg( 0, std::ios::end );
    const auto size = mf.tellg();
    mf.seekg( 0 );
    String content;
    if (size > 0) {
        content.resize( static_cast<size_t>( size ) );
        mf.read( content.data(), static_cast<std::streamsize>( content.size() ) );
    }

    StringView text( content );
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find( '\n', pos );
        if (end == StringView::npos)
            end = text.size();

        StringView raw = text.substr( pos, end - pos );
        if (!raw.empty() && raw.back() == '\r')
            raw.remove_suffix( 1 );

        StringView line = trim_impl( raw );
        pos             = ( end == text.size() ? end : end + 1 );

        if (line.empty() || is_comment( line ))
            continue;

        if (!is_valid_name( line )) {
            packages.clear();
            return Error::ERR_FILE_CORRUPT;
        }

        String pak_name = with_pak_suffix( line );
        Error err       = open_pack( p_filepath.parent_path() / pak_name );
        if (NC_FAILED( err )) {
            NC_LOG_ERROR_C( log::IO, "Failed opening pack '{}' listed in manifest.txt", pak_name );
            packages.clear();
            return err;
        }
    }

    return Error::OK;
}

Ref<ResourcePack> PackManifest::find_package( StringView p_filename ) const
{
    const String key = with_pak_suffix( p_filename );
    for (const auto& p : packages) {
        if (with_pak_suffix( p->get_filename() ) == key)
            return p;
    }
    return nullptr;
}

String PackManifest::serialize() const
{
    String out;
    out.reserve( packages.size() * 32 );
    for (const auto& n : packages) {
        if (!n->get_filename().empty()) {
            out += n->get_filename();
            out += '\n';
        }
    }
    return out;
}

void PackManifest::clear()
{
    packages.clear();
}

} // namespace nc
