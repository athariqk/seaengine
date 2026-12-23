// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: string.h

#pragma once

#include <cctype>
#include <string>
#include <string_view>

#include "memory.h"

namespace nc {

using String = std::basic_string<char, std::char_traits<char>, NcAllocator<char>>;

/**
 * @brief Non-owning view of string.
 */
using StringView = std::basic_string_view<char>;

namespace str {

inline String to_lower_copy( StringView p_value )
{
    String out( p_value.data(), p_value.size() );
    for (char& c : out)
        c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
    return out;
}

inline bool equals_ignore_case( StringView p_a, StringView p_b )
{
    if (p_a.size() != p_b.size())
        return false;

    for (size_t i = 0; i < p_a.size(); ++i) {
        const auto left  = std::tolower( static_cast<unsigned char>( p_a[i] ) );
        const auto right = std::tolower( static_cast<unsigned char>( p_b[i] ) );
        if (left != right)
            return false;
    }
    return true;
}

inline const char* or_null( const char* p_text )
{
    return p_text ? p_text : "<null>";
}

inline const char* or_null( StringView p_text )
{
    return !p_text.empty() ? p_text.data() : "<null>";
}

} // namespace str

} // namespace nc
