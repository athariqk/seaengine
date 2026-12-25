// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: render_service.h

#pragma once

#include <memory>

#include <ncore/foundation/collection.h>
#include <ncore/services/service.h>
#include <ncore/structs/color.h>
#include <ncore/structs/matrix.h>
#include <ncore/structs/rid.h>
#include <ncore/structs/vector.h>

#include "gfx_interface.h"
#include "renderer/material_desc.h"
#include "renderer/mesh_desc.h"
#include "renderer/render_stats.h"
#include "renderer/render_type.h"
#include "renderer/shader_program_desc.h"
#include "renderer/texture_desc.h"
#include "renderer/vertex_format.h"
#include "renderer/post_process.h"

namespace nc {

/**
 * @brief RenderService keeps all funtionalities for rendering stuff on-screen and off-screen.
 */
class NCAPI RenderService : public IService {
    NCLASS( RenderService, IService )

public:
    struct NCAPI RenderSettings {
        NC_PROPERTY() bool vsync = true;
    };

    const RenderSettings& get_settings() const NC_LIFETIME_BOUND
    {
        return settings;
    }

    RenderService();
    ~RenderService() override;

    Error init( const Ref<ConfigFile>& p_cfg_file ) override;
    void shutdown() override;

    RID swapchain_create(
        void* p_whnd, Vec2i p_size, gfx::TextureFormat p_color_format = gfx::TextureFormat::RGBA8_UNORM_SRGB,
        gfx::TextureFormat p_depth_format = gfx::TextureFormat::D32_FLOAT
    );
    /**
     * @brief Set the width and height of given swapchain.
     */
    void swapchain_set_size( RID swapchain, Vec2i size );
    /**
     * @brief Return the width and height of given swapchain.
     */
    Vec2i swapchain_get_size( RID swapchain );
    /**
     * @brief Return the primary swapchain RID. Invalid RID if none exists.
     */
    RID swapchain_get_primary() const;
    void swapchain_destroy( RID swapchain );

    /**
     * @brief Create a GPU shader program from a description object.
     */
    RID shader_program_create( const ShaderProgramDesc& p_desc );

    RID texture_2d_create( const Texture2DDesc& p_desc, bool p_updatable = false );
    void texture_data_update(
        RID texture, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t row_pitch_bytes,
        const void* p_data
    );
    /**
     * @brief Create a cube-mapped texture from a description object.
     */
    RID texture_cube_create( const TextureCubeDesc& p_desc );
    /**
     * @brief Create a new renderable texture, sampleable by shaders.
     * @return render_texture RID.
     */
    RID texture_render_create( Vec2i size, gfx::TextureFormat format = gfx::TextureFormat::RGBA8_UNORM );
    /**
     * @brief Retrieve a texture view.
     */
    void* texture_view_get( RID texture, gfx::TextureViewType view );
    /**
     * @brief Copy data from source texture into destination texture.
     * @param p_src Source texture to copy from.
     * @param p_dest Destination texture, or if none (RID=0), will be the primary swapchain.
     */
    void texture_blit( RID p_src, RID p_dest = 0 );

    RID buffer_create( const gfx::BufferDesc& desc );
    /**
     * @brief Change what's inside an existing buffer.
     * @param p_buffer The existing GPU buffer.
     * @param p_src Source data to copy into the buffer.
     */
    void buffer_data_write( RID p_buffer, const void* p_src, size_t p_src_size );
    /**
     * @brief Read data from an existing buffer.
     */
    void buffer_data_read( RID p_buffer, void* p_dst, size_t p_dst_size );
    /**
     * @brief Copy data from one buffer to another.
     * @param p_src_buffer RID handle of source buffer.
     * @param p_dst_buffer RID handle of destination buffer.
     */
    void buffer_blit( RID p_src_buffer, RID p_dst_buffer );

    /**
     * @brief Create the binding and mapping of a uniform set.
     *
     * A uniform set is associated with a particular shader program on a specific binding set.
	 *
     * NOTE: currently includes all of the shader's reflected bindable parameters at `p_set`.
     */
    RID uniform_set_create( RID p_shader, gfx::BindingSet p_set, Span<const gfx::ResourceMappingEntry> p_uniforms );
    /**
     * @brief Rebind an existing uniform set to new uniforms.
     *
     * The uniform entry count and kinds
     * must match the original set.
     */
    void uniform_set_update( RID p_uniform_set, Span<const gfx::ResourceMappingEntry> p_uniforms );
    /**
     * @brief Commit uniforms in the given set to the device context.
     */
    void uniform_set_bind( RID p_uniform_set );

    void set_inline_constants(
        RID p_uniform_set, const char* name, const void* data, gfx::ShaderStage p_stages, uint32_t p_offset_uints,
        uint32_t p_count_uints
    );

    /**
     * @brief Create a GPU material instance from a description object.
     *
     * A material owns its parameter buffer and its uniform set.
     */
    RID material_create( const MaterialCreateDesc& p_desc );
    /**
     * @brief Write raw bytes into the material parameter block at given offset.
     */
    void material_set_data( RID p_material, uint32_t p_offset, const void* p_data, size_t p_data_size );
    /**
     * @brief Bind a texture to a reflected material parameter by name.
     */
    void material_set_texture( RID p_material, StringView p_param_name, RID p_texture );
    void material_set_draw_mode( RID p_material, gfx::FillMode p_mode );
    /**
     * @brief Whether a material's shader declares a non-opaque blend preset.
     */
    bool material_is_transparent( RID p_material );

    /**
     * @brief Upload CPU mesh data into the current GPU device.
     * @return A new RID handle to the mesh buffer object.
     */
    RID mesh_create( const MeshUploadDesc& p_desc );
    void mesh_set_layer( RID p_mesh, uint16_t p_layer );

    RID compute_pipeline_create( RID p_shader, Span<const RID> p_uniform_sets );
    void compute_pipeline_bind( RID pipeline );
    /**
     * @brief Executes a dispatch compute command.
     * @param x The number of thread groups dispatch in X direction.
     * @param y The number of thread groups dispatch in Y direction.
     * @param z The number of thread groups dispatch in Z direction.
     */
    void compute_dispatch( uint32_t x, uint32_t y, uint32_t z );

    RID camera_create();
    void camera_set_transform( RID camera, const Mat4f& p_transform );
    /**
     * @brief Set the projection inputs of a spatial camera.
     */
    void camera_set_projection( RID camera, float p_fov, float p_z_near, float p_z_far );
    void camera_set_display_size( RID camera, Vec2i p_size );
    Mat4f camera_get_transform( RID camera );
    Mat4f camera_get_perspective_proj( RID camera );

    RID spatial_item_create();
    void spatial_item_set_mesh( RID p_spatial_item, RID p_gpu_mesh );
    /**
     * @brief Get GPU mesh bound to a spatial item (0 when none/unowned).
     */
    RID spatial_item_get_mesh( RID p_spatial_item );
    void spatial_item_set_transform( RID p_spatial_item, const Mat4f& p_transform );
    void spatial_item_set_material( RID p_spatial_item, RID p_material );
    /**
     * @brief Set the default instance count used when spatial_item_draw() passes 0.
     */
    void spatial_item_set_instancing( RID p_spatial_item, uint32_t p_instance_count );
    /**
     * @brief Queue a spatial (3D) item to be rendered next frame.
	 * @param p_spatial_item The spatial item.
     * @param p_layer_index Mesh layer, or 0xFFFF to use the mesh's active layer.
     * @param p_instance_count Instance count override, or 0 to use the item's default.
     */
    void spatial_item_draw( RID p_spatial_item, uint16_t p_layer_index = 0xFFFF, uint32_t p_instance_count = 0 );

    RID canvas_item_create();
    void canvas_item_set_transform( RID p_canvas_item, const Mat3f& p_transform );
    void canvas_item_set_material( RID p_canvas_item, RID p_material );
    void canvas_item_set_clipping( RID p_canvas_item, Rect2i p_clip );
    void canvas_item_add_triangles( RID p_canvas_item, Span<const Vertex2D> p_verts, Span<const uint32_t> p_indices );
    /**
     * @brief Add a simple 2D rectangle to the canvas item.
     */
    void canvas_item_add_quad(
        RID p_canvas_item, Vec2f p_points[4], Rect2i p_uv_rect = Rect2i( 0, 0, 1, 1 ),
        Color p_tint = Color( 255, 255, 255, 255 ), RID p_texture = 0
    );
    /**
     * @brief Draw a canvas (2D) item.
     *
     * Pushes a new Canvas draw call to the draw list to be rendered next frame.
     */
    void canvas_item_draw( RID p_canvas_item, uint32_t z_order = 0 );
    void canvas_item_draw(
        RID p_canvas_item, Span<const Vertex2D> p_verts_override, Span<const uint32_t> p_indices_override,
        RID p_texture_override, Rect2i p_clip_override, uint32_t z_order = 0
    );

    /**
     * @brief Prepare a new frame. Must be called once before render_view().
     */
    void prepare_frame( float delta_time );

    /**
     * @brief Describes one composited view.
     */
    struct RenderViewDesc {
        RID color_texture; // Target color render_texture RID. Uses the primary swapchain if unset.
        RID depth_texture; // Target depth render_texture RID. Ignored for the primary swapchain.
        Rect2i rectangle;  // Target render dimensions. Zero size falls back to the target size.
        Color clear_color = Color( 0, 0, 0, 255 );
        bool clear        = true;
        RID camera;              // A spatial camera. Invalid RID skips the spatial pass.
        bool draw_canvas = true; // Draw the queued canvas items after the spatial pass.
    };

    /**
     * @brief Compose one view into the described target.
     *
     * Resolves the target once, then invokes the spatial _renderer (if a camera is
     * given) followed by the canvas _renderer (if draw_canvas is set).
     */
    void render_view( const RenderViewDesc& p_desc );

    /// Replace the post-process effect chain owned by the renderer.
    void post_set_effects( Span<const PostEffectDesc> p_effects );
    /// Append one effect to the owned chain.
    void post_add_effect( const PostEffectDesc& p_effect );
    /// Clear the owned effect chain.
    void post_clear_effects();

    /**
     * @brief Run the owned post-process chain after render_view().
     *
     * Samples scene_color (and optional scene_depth), runs each effect fullscreen,
     * and writes the last effect to final_target (0 = primary swapchain).
     * Call order: prepare_frame → render_view* → render_post* → present.
     */
    void render_post( const PostProcessDesc& p_desc );

    /**
     * @brief Present and end the frame. Must be called after all render_view() calls.
     */
    void present();

    bool owns( RID p_rid );
    /**
     * @brief Free any previously allocated RIDs from methods
     * in this class that return RID.
     * @return True if is owned and succesfully freed.
     */
    bool free( RID p_rid );

    /**
     * @brief Return the internal render hardware interface for advanced use.
     */
    GfxInterface* get_graphics_api() NC_LIFETIME_BOUND
    {
        return gfx_api.get();
    }

    /**
     * @brief Monotonic counter of the graphics device generation.
     *
     * Resources compare the value they prepared against to decide whether their
     * handles are still valid on the current device.
     */
    uint32_t get_device_revision() const;

    /**
     * @brief Return the render statistics result for one frame.
     */
    RenderStats get_stats() const;

private:
    RenderSettings settings;
    Ptr<GfxInterface> gfx_api;
    RID gfx_device_ctx; // The handle of current RHI device context for gfx ops
    HashSet<RID> swapchains;
    RID primary_swapchain;

    struct Impl;
    Ptr<Impl> pImpl;
};

} // namespace nc
