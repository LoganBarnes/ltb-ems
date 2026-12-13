#version 460
#extension GL_EXT_ray_tracing : require
#extension GL_GOOGLE_include_directive : require

#include "payload.glsl"

// A ray that hit nothing sees the sky.

layout(location = 0) rayPayloadInEXT RayPayload payload;

void main() {
    const vec3 horizon = vec3(0.80, 0.86, 0.95);
    const vec3 zenith  = vec3(0.25, 0.45, 0.85);

    // +z is up.
    float height = clamp(gl_WorldRayDirectionEXT.z, 0.0, 1.0);

    payload.hit   = false;
    payload.color = mix(horizon, zenith, height);
}
