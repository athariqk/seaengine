// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.

#pragma once

#include <cstddef>
#include <cstdint>

#include <ncore/foundation/collection.h>
#include <ncore/services/video/gfx_types.h>
#include <ncore/types/typedb.h>

namespace nc {

/**
 * @brief Description of a 2D texture upload.
 *
 * `data` may hold a packed mip chain: mip 0 (`width` x `height`) followed by
 * each smaller level, where mip `m` has dimensions
 * `max(1, width >> m) x max(1, height >> m)`. Each level is stored row-major,
 * tightly packed. Empty data creates an uninitialized (or later-updated)
 * texture.
 */
struct NCAPI Texture2DDesc {
    uint32_t width            = 0;
    uint32_t height           = 0;
    uint32_t mip_count        = 1;
    gfx::TextureFormat format = gfx::TextureFormat::RGBA8_UNORM;
    /// Packed mip chain as described above; may be empty for an uninitialized texture.
    Span<const std::byte> data;
    bool updatable = false;
    StringView debug_name;
};

/**
 * @brief Neutral description of a cube-map upload.
 *
 * `faces`
 */
struct NCAPI TextureCubeDesc {
    uint32_t face_size           = 0;
    uint32_t mip_count           = 1;
    gfx::TextureFormat format    = gfx::TextureFormat::RGBA8_UNORM;
    /**
     * Packed cube data laid out face-major: for each face in +X, -X, +Y, -Y, +Z, -Z
     * order, the face's mip levels from largest (mip 0) to smallest. Each mip level
     * holds `mip_size * mip_size` texels where `mip_size = max(1, face_size >> mip)`,
     * stored row-major and tightly packed. This matches Diligent's
     * `ArraySlice * MipLevels + MipSlice` subresource order.
     */
    Span<const std::byte> faces;
    StringView debug_name;
};

} // namespace nc
