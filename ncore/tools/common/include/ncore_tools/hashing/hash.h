// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: ncore_tools/hashing/hash.h

#pragma once

#include <cstddef>
#include <cstdint>

#include <ncore/foundation/collection.h>
#include <ncore/foundation/string.h>
#include <ncore_tools/export.h>
#include <ncore_tools/filesystem/path.h>

namespace nc::tools {

/**
 * @brief Incremental FNV-1a 64-bit hasher.
 *
 * Combines metadata and file contents in a deterministic order. `update_file`
 * hashes the file's length followed by its raw bytes, matching the previous
 * dependency-chain fingerprint.
 */
class NCTOOLS_API Fnv1a64 {
public:
    static constexpr uint64_t OFFSET_BASIS = 14695981039346656037ull;
    static constexpr uint64_t PRIME        = 1099511628211ull;

    Fnv1a64() = default;
    explicit Fnv1a64( uint64_t p_seed ) noexcept : _state( p_seed ) {}

    void update( const void* p_data, size_t p_size );
    void update( uint64_t p_value );
    void update( StringView p_text );
    bool update_file( const PlatformPath& p_file );

    uint64_t value() const noexcept
    {
        return _state;
    }

    void reset() noexcept
    {
        _state = OFFSET_BASIS;
    }

private:
    uint64_t _state = OFFSET_BASIS;
};

} // namespace nc::tools
