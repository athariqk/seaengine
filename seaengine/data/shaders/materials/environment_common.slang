// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: environment_common.slang
// Include-only helpers shared by material shaders that consume an EnvironmentMap.

// Evaluate L2 real spherical-harmonic irradiance/pi coefficients
// (EnvironmentMap::get_irradiance_sh) along direction n.
float3 sh_irradiance(float3 n, float3 sh[9]) {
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

// ACES filmic tone map (Narkowicz fit); input is linear-exposed radiance.
float3 aces_tonemap(float3 x) {
    x = max(x, float3(0.0));
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}
