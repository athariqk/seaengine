// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: scene.slang

implementing common;

public struct SceneData
{
    public uint32_t RenderWidth;
    public uint32_t RenderHeight;
    // The current camera's transform.
    public float4x4 CameraMatrix;
    public float4x4 ViewMatrix;
    // The current camera's inverse matrix pre-multiplied with the projection matrix.
    public float4x4 ViewProjMatrix;
    // Elapsed time in seconds.
    public float Time;
    // Elapsed time between frames.
    public float DeltaTime;
    // Near/far clipping planes of the current camera.
    public float ZNear;
    public float ZFar;
};

[[vk::binding(0, 0)]] public ConstantBuffer<SceneData> g_Scene;

public uint get_render_width() { return g_Scene.RenderWidth; }
public uint get_render_height() { return g_Scene.RenderHeight; }
public float get_time() { return g_Scene.Time; }
public float get_delta_time() { return g_Scene.DeltaTime; }
public float3 get_camera_position() { return g_Scene.CameraMatrix._14_24_34; }
// Returns the 3D scene's view-projection matrix.
public float4x4 get_view_proj_matrix() { return g_Scene.ViewProjMatrix; }
public float get_z_near() { return g_Scene.ZNear; }
public float get_z_far() { return g_Scene.ZFar; }
public float4x4 get_camera_matrix() { return g_Scene.CameraMatrix; }
public float4x4 get_view_matrix() { return g_Scene.ViewMatrix; }
