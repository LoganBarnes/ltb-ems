#version 460
#extension GL_EXT_ray_tracing : require

// A ray towards the light that hit nothing: the point it started from is lit.

layout(location = 1) rayPayloadInEXT bool in_shadow;

void main() {
    in_shadow = false;
}
