// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: ncore_tools/hashing/hash.cpp

#include <array>
#include <filesystem>
#include <fstream>
#include <system_error>

#include <ncore_tools/hashing/hash.h>

namespace nc::tools {

void Fnv1a64::update( const void* p_data, size_t p_size )
{
    if (!p_data || p_size == 0)
        return;

    const auto* bytes = static_cast<const uint8_t*>( p_data );
    for (size_t i = 0; i < p_size; ++i) {
        _state ^= bytes[i];
        _state *= PRIME;
    }
}

void Fnv1a64::update( uint64_t p_value )
{
    std::array<uint8_t, 8> bytes{};
    for (size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<uint8_t>( ( p_value >> ( i * 8 ) ) & 0xFF );
    update( bytes.data(), bytes.size() );
}

void Fnv1a64::update( StringView p_text )
{
    update( p_text.data(), p_text.size() );
}

bool Fnv1a64::update_file( const PlatformPath& p_file )
{
    std::error_code ec;
    const uint64_t size = static_cast<uint64_t>( std::filesystem::file_size( p_file, ec ) );
    if (ec)
        return false;

    std::ifstream in( p_file, std::ios::binary );
    if (!in.is_open())
        return false;

    update( size );

    std::array<char, 64 * 1024> buffer{};
    for (;;) {
        in.read( buffer.data(), static_cast<std::streamsize>( buffer.size() ) );
        const std::streamsize read = in.gcount();
        if (read > 0)
            update( buffer.data(), static_cast<size_t>( read ) );
        if (!in)
            break;
    }

    return in.eof() && !in.bad();
}

} // namespace nc::tools
