#version 460
#extension GL_EXT_ray_tracing : require
#extension GL_GOOGLE_include_directive : require

#include "payload.glsl"

// A ray that hit nothing left the scene. The ray generation shader decides what it sees.

layout(location = 0) rayPayloadInEXT RayPayload payload;

void main() {
    payload.hit = false;
}
