// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: path.h

#pragma once

#include <filesystem>

namespace nc::tools {

using PlatformPath = std::filesystem::path;

inline bool is_path_under( const PlatformPath& p_path, const PlatformPath& p_what )
{
    if (p_path.empty() || p_what.empty())
        return false;

    const PlatformPath relative = p_path.lexically_relative( p_what );
    if (relative.empty() || relative.is_absolute())
        return false;

    const PlatformPath::iterator first = relative.begin();
    return first != relative.end() && *first != ".." && *first != ".";
}

inline PlatformPath normalize_absolute( const PlatformPath& p_path )
{
    std::error_code ec;
    const PlatformPath absolute = std::filesystem::absolute( p_path, ec );
    if (ec)
        return p_path.lexically_normal();
    return absolute.lexically_normal();
}

} // namespace nc::tools
