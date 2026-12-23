// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: mesh.cpp

#include <ncore/runtime/resources/mesh.h>
#include <ncore/runtime/scene.h>
#include <ncore/services/servicedb.h>
#include <ncore/services/video/render_service.h>

#include "service_helpers.h"

namespace nc {

namespace {

/**
 * @brief Compute mesh bounds from raw vertex data (position = first 3 floats).
 */
AABB bounds_from_vertices( Span<const std::byte> p_vertices, uint32_t p_stride )
{
    if (p_stride < sizeof( float ) * 3 || p_vertices.size() < p_stride)
        return AABB{};

    const auto* first = reinterpret_cast<const float*>( p_vertices.data() );
    Vec3f lo( first[0], first[1], first[2] );
    Vec3f hi = lo;

    const size_t count = p_vertices.size() / p_stride;
    for (size_t i = 1; i < count; ++i) {
        const auto* v = reinterpret_cast<const float*>( p_vertices.data() + i * p_stride );
        lo            = Vec3f( std::min( lo.x, v[0] ), std::min( lo.y, v[1] ), std::min( lo.z, v[2] ) );
        hi            = Vec3f( std::max( hi.x, v[0] ), std::max( hi.y, v[1] ), std::max( hi.z, v[2] ) );
    }
    return AABB( lo, hi );
}

} // namespace

//------------------------------------------------------------------------------

Mesh::Mesh( const MeshDesc& p_desc ) : _desc( p_desc )
{
    on_loaded();
}

Mesh::~Mesh()
{
    release();
}

void Mesh::on_loaded()
{
    // synthesize a whole-mesh layer when no mesh layer were provided.
    if (_desc.layer_count == 0 && !_desc.indices.empty()) {
        auto& layer       = _desc.layers[0];
        layer.first_index = 0;
        layer.index_count = static_cast<uint32_t>( _desc.indices.size() );
        layer.base_vertex = 0;
        layer.bounds      = bounds_from_vertices(
            Span<const std::byte>( _desc.vertices.data(), _desc.vertices.size() ), _desc.vertex_stride
        );
        _desc.layer_count = 1;
    }

    NC_ASSERT_MSG( _desc.layer_count > 0, "Mesh must have at least one layer" );
}

bool Mesh::refresh_from( IResource* p_source )
{
    if (!p_source)
        return false;

    // The bound material lives inside MeshDesc but is a live dependency, not
    // serialized state; keep its identity across the reload.
    Ref<Material> keep_material = _desc.material;

    if (!IResource::refresh_from( p_source ))
        return false;

    _desc.material = std::move( keep_material );
    return true;
}

size_t Mesh::get_size_bytes() const
{
    return _desc.vertices.size() + _desc.indices.size();
}

RID Mesh::install( AppContext& p_app_ctx )
{
    if (is_installed_alive( _renderer, _installed_rid, _service_revision ))
        return _installed_rid;

    RenderService* renderer_now = p_app_ctx.services.resolve<RenderService>();
    if (!renderer_now || _desc.vertices.empty() || _desc.indices.empty() || _desc.vertex_stride == 0)
        return _installed_rid;

    release();

    MeshUploadDesc upload{};
    upload.vertices      = Span<const std::byte>( _desc.vertices.data(), _desc.vertices.size() );
    upload.indices       = Span<const uint32_t>( _desc.indices.data(), _desc.indices.size() );
    upload.vertex_stride = _desc.vertex_stride;
    upload.layers        = Span<const MeshLayerDesc>( _desc.layers, _desc.layer_count );

    RID rid = renderer_now->mesh_create( upload );
    if (!rid.is_valid())
        return _installed_rid;

    _renderer = renderer_now;
    set_installed( rid, renderer_now->get_device_revision() );
    return _installed_rid;
}

void Mesh::release()
{
    if (is_installed_alive( _renderer, _installed_rid, _service_revision ))
        _renderer->free( _installed_rid );
    _installed_rid = RID::INVALID;
    _renderer      = nullptr;
}

Span<const MeshLayerDesc> Mesh::get_layers() const
{
    return Span<const MeshLayerDesc>( _desc.layers, _desc.layer_count );
}

Span<const std::byte> Mesh::get_vertices( const uint8_t p_layer_index ) const
{
    const auto& layer   = _desc.layers[p_layer_index];
    const size_t offset = static_cast<size_t>( layer.base_vertex ) * _desc.vertex_stride;
    NC_ASSERT( offset <= _desc.vertices.size() );
    return Span<const std::byte>( _desc.vertices.data() + offset, _desc.vertices.size() - offset );
}

Span<const uint32_t> Mesh::get_indices( const uint8_t p_layer_index ) const
{
    const auto& layer = _desc.layers[p_layer_index];
    return Span<const uint32_t>( _desc.indices.data() + layer.first_index, layer.index_count );
}

AABB Mesh::get_bounds( const uint8_t p_layer_index ) const
{
    return _desc.layers[p_layer_index].bounds;
}

uint32_t Mesh::get_vertex_stride() const
{
    return _desc.vertex_stride;
}

Ref<Material> Mesh::get_material() const
{
    return _desc.material;
}

void Mesh::set_material( const Ref<Material>& p_material )
{
    _desc.material = p_material;
}

size_t Mesh::vertex_count( const uint8_t p_layer_index ) const
{
    auto vertices = get_vertices( p_layer_index );
    return _desc.vertex_stride ? vertices.size() / _desc.vertex_stride : 0;
}

size_t Mesh::index_count( const uint8_t p_layer_index ) const
{
    return _desc.layers[p_layer_index].index_count;
}

static constexpr Array<Vertex3D, 24> CUBE_VERTS = {
    //  px,    py,    pz,    nx,    ny,    nz,    tx,   ty,   tz,   tw,   u,    v,    u2,   v2,   color
    Vertex3D{ -1.0f, -1.0f, -1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ -1.0f, 1.0f, -1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ 1.0f, 1.0f, -1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ 1.0f, -1.0f, -1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0xFFFFFFFF },

    Vertex3D{ -1.0f, -1.0f, -1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ -1.0f, -1.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ 1.0f, -1.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ 1.0f, -1.0f, -1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0xFFFFFFFF },

    Vertex3D{ 1.0f, -1.0f, -1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ 1.0f, -1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ 1.0f, 1.0f, -1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF },

    Vertex3D{ 1.0f, 1.0f, -1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ 1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ -1.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ -1.0f, 1.0f, -1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0xFFFFFFFF },

    Vertex3D{ -1.0f, 1.0f, -1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ -1.0f, 1.0f, 1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ -1.0f, -1.0f, 1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ -1.0f, -1.0f, -1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0xFFFFFFFF },

    Vertex3D{ -1.0f, -1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ 1.0f, -1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF },
    Vertex3D{ -1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFF }
};
static constexpr Array<uint32_t, 36> CUBE_INDICES = {
    // Front Face (Z = -1)
    2, 0, 1, 2, 3, 0,
    // Bottom Face (Y = -1)
    5, 4, 6, 4, 7, 6,
    // Right Face (X = +1)
    9, 8, 10, 8, 11, 10,
    // Top Face (Y = +1)
    13, 12, 14, 12, 15, 14,
    // Left Face (X = -1)
    17, 16, 18, 16, 19, 18,
    // Back Face (Z = +1)
    22, 20, 21, 22, 23, 20
};

CubeMesh::CubeMesh() :
    Mesh(
        MeshDesc{
            .vertices = Blob(
                reinterpret_cast<std::byte const*>( CUBE_VERTS.data() ),
                reinterpret_cast<std::byte const*>( CUBE_VERTS.data() + CUBE_VERTS.size() )
            ),
            .indices       = DynamicArray<uint32_t>( CUBE_INDICES.data(), CUBE_INDICES.data() + CUBE_INDICES.size() ),
            .vertex_stride = sizeof( Vertex3D ),
            .material      = {},
        }
    )
{}

PlaneMesh::PlaneMesh( uint32_t x_segments, uint32_t z_segments ) : Mesh( build_mesh_desc( x_segments, z_segments ) ) {}

MeshDesc PlaneMesh::build_mesh_desc( uint32_t x_segments, uint32_t z_segments )
{
    NC_ASSERT_MSG( x_segments >= 1 && z_segments >= 1, "PlaneMesh segments must be >= 1" );

    const uint32_t vert_count = ( x_segments + 1 ) * ( z_segments + 1 );

    Blob vertices( static_cast<size_t>( vert_count ) * sizeof( Vertex3D ) );
    auto* verts = reinterpret_cast<Vertex3D*>( vertices.data() );

    for (uint32_t j = 0; j <= z_segments; j++) {
        for (uint32_t i = 0; i <= x_segments; i++) {
            const float x = -1.0f + 2.0f * ( static_cast<float>( i ) / static_cast<float>( x_segments ) );
            const float z = 1.0f - 2.0f * ( static_cast<float>( j ) / static_cast<float>( z_segments ) );
            const float u = static_cast<float>( i ) / static_cast<float>( x_segments );
            const float v = static_cast<float>( j ) / static_cast<float>( z_segments );

            verts[j * ( x_segments + 1 ) + i] =
                Vertex3D{ x, 0.0f, z, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, u, v, u, v, 0xFFFFFFFF };
        }
    }

    DynamicArray<uint32_t> indices;
    indices.reserve( static_cast<size_t>( x_segments ) * z_segments * 6 );

    for (uint32_t j = 0; j < z_segments; j++) {
        for (uint32_t i = 0; i < x_segments; i++) {
            const uint32_t v00 = static_cast<uint32_t>( j * ( x_segments + 1 ) + i );
            const uint32_t v01 = static_cast<uint32_t>( ( j + 1 ) * ( x_segments + 1 ) + i );
            const uint32_t v10 = static_cast<uint32_t>( j * ( x_segments + 1 ) + i + 1 );
            const uint32_t v11 = static_cast<uint32_t>( ( j + 1 ) * ( x_segments + 1 ) + i + 1 );

            // CCW from +Y (outward).
            indices.push_back( v00 );
            indices.push_back( v11 );
            indices.push_back( v01 );
            indices.push_back( v00 );
            indices.push_back( v10 );
            indices.push_back( v11 );
        }
    }

    return MeshDesc{
        .vertices      = std::move( vertices ),
        .indices       = std::move( indices ),
        .vertex_stride = sizeof( Vertex3D ),
        .material      = {},
    };
}

// clang-format off
static constexpr Array<Vertex2D, 4> QUAD_2D_VERTS   = { {
    //  x      y      u     v     color
    { -0.5f, -0.5f, 0.0f, 0.0f, 0xFFFFFFFF },  // 0: bottom-left
    {  0.5f, -0.5f, 1.0f, 0.0f, 0xFFFFFFFF },  // 1: bottom-right
    {  0.5f,  0.5f, 1.0f, 1.0f, 0xFFFFFFFF },  // 2: top-right
    { -0.5f,  0.5f, 0.0f, 1.0f, 0xFFFFFFFF },  // 3: top-left
} };
static constexpr Array<uint32_t, 6> QUAD_2D_INDICES = { {
    0, 1, 2,
    2, 3, 0,
} };
// clang-format on

QuadMesh2d::QuadMesh2d() :
    Mesh(
        MeshDesc{
            .vertices = Blob(
                reinterpret_cast<std::byte const*>( QUAD_2D_VERTS.data() ),
                reinterpret_cast<std::byte const*>( QUAD_2D_VERTS.data() + QUAD_2D_VERTS.size() )
            ),
            .indices =
                DynamicArray<uint32_t>( QUAD_2D_INDICES.data(), QUAD_2D_INDICES.data() + QUAD_2D_INDICES.size() ),
            .vertex_stride = sizeof( Vertex2D ),
            .material      = {},
        }
    )
{}

} // namespace nc
