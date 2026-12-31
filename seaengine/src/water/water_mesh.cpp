// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: water_mesh.cpp

#include "water_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <ncore/graphics/vertex_format.h>
#include <ncore/runtime/resources/mesh.h>

using namespace nc;

constexpr uint64_t INVALID      = UINT64_MAX;
constexpr uint32_t MAX_VERTICES = UINT32_MAX;
constexpr uint32_t MAX_LEVELS   = 24;

struct ClipmapDesc {
    uint32_t cells;
    float base_spacing;
    int32_t half;
    int32_t hole;
    uint32_t levels;
    uint32_t refinement;
};

// Sanitize parameters + resolve the level count (auto or explicit).
ClipmapDesc sanitize( WaterMeshDesc const& desc_in )
{
    ClipmapDesc d{};

    d.cells = std::max( 4u, desc_in.cells );
    d.cells = ( d.cells + 3u ) & ~3u; // multiple of 4 so the hole edge lands on vertices

    d.base_spacing = std::max( desc_in.base_spacing, 0.01f );
    d.half         = static_cast<int32_t>( d.cells / 2 );
    d.hole         = static_cast<int32_t>( d.cells / 4 );

    uint32_t levels = desc_in.levels;
    if (levels == 0) {
        levels      = 1;
        float reach = static_cast<float>( d.half ) * d.base_spacing;
        while (reach < desc_in.horizon && levels < MAX_LEVELS) {
            reach *= 2.0f;
            ++levels;
        }
    }
    d.levels     = std::clamp( levels, 1u, MAX_LEVELS );
    d.refinement = std::clamp( desc_in.center_refinement, 0u, 4u );
    return d;
}

struct LevelGeom {
    float sp;
    float half_ext;
    bool has_hole;
    float half_ext_uv;
};

uint32_t total_levels( ClipmapDesc const& d )
{
    return d.levels + d.refinement;
}

LevelGeom level_geom( ClipmapDesc const& d, uint32_t L )
{
    LevelGeom g{};
    g.sp       = std::ldexp( d.base_spacing, static_cast<int>( L ) - static_cast<int>( d.refinement ) );
    g.half_ext = static_cast<float>( d.half ) * g.sp;
    g.has_hole = L > 0;

    // Outermost level has no coarser parent to morph toward; the shader
    // detects this by a negated half-extent and skips the seam morph.
    g.half_ext_uv = ( L + 1 == total_levels( d ) ) ? -g.half_ext : g.half_ext;
    return g;
}

// Flat skirt around the outermost level: 4*cells trapezoids from the level's
// outer edge out to `far_extent`. Inner vertices coincide with the level's edge.
void build_far_skirt(
    ClipmapDesc const& d, LevelGeom const& g, float far_extent, DynamicArray<Vertex3D>& vertices,
    DynamicArray<uint32_t>& indices
)
{
    const int32_t n   = static_cast<int32_t>( d.cells );
    const float scale = far_extent / g.half_ext;

    auto make = [&]( float x, float z ) -> uint32_t {
        const uint32_t idx = static_cast<uint32_t>( vertices.size() );
        vertices.push_back(
            Vertex3D{
                x, 0.0f, z, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, -1.0f, x, z, g.sp,
                g.half_ext_uv, // negative on the outermost level -> no morph
                0xFFFFFFFF
            }
        );
        return idx;
    };

    // Walk the outer boundary of the level grid: 4 sides, n cells each, same
    // direction everywhere so the winding is consistent.
    auto boundary = [&]( int32_t k, int32_t& ix, int32_t& iz ) {
        const int32_t side = k / n, t = k % n;
        switch (side) {
            case 0:
                ix = -d.half + t;
                iz = -d.half;
                break; // bottom, +x
            case 1:
                ix = d.half;
                iz = -d.half + t;
                break; // right,  +z
            case 2:
                ix = d.half - t;
                iz = d.half;
                break; // top,    -x
            default:
                ix = -d.half;
                iz = d.half - t;
                break; // left,   -z
        }
    };

    const int32_t count = 4 * n;
    DynamicArray<uint32_t> inner( count ), outer( count );
    for (int32_t k = 0; k < count; ++k) {
        int32_t ix, iz;
        boundary( k, ix, iz );
        const float x = static_cast<float>( ix ) * g.sp;
        const float z = static_cast<float>( iz ) * g.sp;
        inner[k]      = make( x, z );
        outer[k]      = make( x * scale, z * scale );
    }

    for (int32_t k = 0; k < count; ++k) {
        const int32_t k1 = ( k + 1 ) % count;

        // Both triangles face +Y
        indices.push_back( inner[k] );
        indices.push_back( inner[k1] );
        indices.push_back( outer[k1] );

        indices.push_back( inner[k] );
        indices.push_back( outer[k1] );
        indices.push_back( outer[k] );
    }
}

// Fills vertices/indices for the cell rect [ix0,ix1) x [iz0,iz1) of one level.
// Positions stay in level-local space (what the water shader expects) and are
// deduplicated within the rect only, so blocks never share vertices.
void build_level_rect(
    ClipmapDesc const& d, LevelGeom const& g, int32_t ix0, int32_t ix1, int32_t iz0, int32_t iz1,
    DynamicArray<Vertex3D>& vertices, DynamicArray<uint32_t>& indices
)
{
    const uint32_t rw = static_cast<uint32_t>( ix1 - ix0 ) + 1;
    const uint32_t rh = static_cast<uint32_t>( iz1 - iz0 ) + 1;

    DynamicArray<uint64_t> remap( static_cast<size_t>( rw ) * rh );
    std::fill( remap.begin(), remap.end(), INVALID );

    // Create a vertex the first time a quad references it.
    auto get_vertex = [&]( int32_t ix, int32_t iz ) -> uint32_t {
        uint64_t& slot = remap[static_cast<size_t>( iz - iz0 ) * rw + static_cast<uint32_t>( ix - ix0 )];
        if (slot == INVALID) {
            slot          = static_cast<uint32_t>( vertices.size() );
            const float x = static_cast<float>( ix ) * g.sp;
            const float z = static_cast<float>( iz ) * g.sp;
            vertices.push_back(
                Vertex3D{
                    x, 0.0f, z,              // position
                    0.0f, 1.0f, 0.0f,        // normal
                    1.0f, 0.0f, 0.0f, -1.0f, // tangent frame (w = -1: bitangent = +Z, matches uv v)
                    x, z,                    // primary UV = local xz
                    g.sp,
                    g.half_ext_uv, // secondary UV = level spacing, ±level half extent (negated on outermost level)
                    0xFFFFFFFF
                }
            );
        }
        return static_cast<uint32_t>( slot );
    };

    for (int32_t iz = iz0; iz < iz1; ++iz) {
        for (int32_t ix = ix0; ix < ix1; ++ix) {
            if (g.has_hole && ix >= -d.hole && ix < d.hole && iz >= -d.hole && iz < d.hole)
                continue;

            const uint32_t v00 = get_vertex( ix, iz );
            const uint32_t v10 = get_vertex( ix + 1, iz );
            const uint32_t v01 = get_vertex( ix, iz + 1 );
            const uint32_t v11 = get_vertex( ix + 1, iz + 1 );

            // Both triangles face +Y
            indices.push_back( v00 );
            indices.push_back( v01 );
            indices.push_back( v11 );

            indices.push_back( v00 );
            indices.push_back( v11 );
            indices.push_back( v10 );
        }
    }
}

nc::Ref<nc::Mesh> create_water_clipmap( WaterMeshDesc const& desc_in )
{
    const ClipmapDesc d = sanitize( desc_in );

    // Vertex-generation block size in cells. Clamp to a divisor of `cells` so
    // blocks tile the level exactly. Blocks currently only bound vertex
    // deduplication; they are not separate draw/cull units (Mesh layers are not
    // populated here).
    uint32_t block = desc_in.chunk_cells ? std::max( 4u, desc_in.chunk_cells ) : d.cells;
    block          = std::min( block, d.cells );
    while (block > 4 && ( d.cells % block ) != 0)
        block >>= 1;

    const uint32_t blocks = d.cells / block;

    MeshDesc mesh{};
    mesh.vertex_stride = sizeof( Vertex3D );

    DynamicArray<Vertex3D> vertices;

    for (uint32_t L = 0; L < total_levels( d ); ++L) {
        const LevelGeom g = level_geom( d, L );

        for (uint32_t bz = 0; bz < blocks; ++bz) {
            for (uint32_t bx = 0; bx < blocks; ++bx) {
                const int32_t ix0 = -d.half + static_cast<int32_t>( bx * block );
                const int32_t iz0 = -d.half + static_cast<int32_t>( bz * block );
                const int32_t ix1 = ix0 + static_cast<int32_t>( block );
                const int32_t iz1 = iz0 + static_cast<int32_t>( block );

                // Skip blocks entirely inside the ring hole.
                if (g.has_hole && ix0 >= -d.hole && ix1 <= d.hole && iz0 >= -d.hole && iz1 <= d.hole)
                    continue;

                build_level_rect( d, g, ix0, ix1, iz0, iz1, vertices, mesh.indices );
            }
        }
    }

    const LevelGeom outer = level_geom( d, total_levels( d ) - 1 );
    if (desc_in.far_extent > d.half * outer.sp) {
        build_far_skirt( d, outer, desc_in.far_extent, vertices, mesh.indices );
    }

    mesh.vertices = Blob(
        reinterpret_cast<std::byte const*>( vertices.data() ),
        reinterpret_cast<std::byte const*>( vertices.data() + vertices.size() )
    );

    return Ref<Mesh>::create( mesh );
}
