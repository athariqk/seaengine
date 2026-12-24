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

// Evaluate L2 real spherical-harmonic irradiance/pi coefficients along direction n.
public float3 sh_irradiance(float3 n, float3 sh[9]) {
    float x = n.x;
    float y = n.y;
    float z = n.z;
    float3 e = sh[0] * 0.28209479177387814
             + sh[1] * (0.4886025119029199 * y)
             + sh[2] * (0.4886025119029199 * z)
             + sh[3] * (0.4886025119029199 * x)
             + sh[4] * (1.0925484305920792 * x * y)
             + sh[5] * (1.0925484305920792 * y * z)
             + sh[6] * (0.31539156525252005 * (3.0 * z * z - 1.0))
             + sh[7] * (1.0925484305920792 * x * z)
             + sh[8] * (0.5462742152960396 * (x * x - y * y));
    return max(e, float3(0.0));
}
