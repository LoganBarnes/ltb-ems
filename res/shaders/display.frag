#version 450

// Draws the rendered image over the whole window. The image is already encoded for
// display (sRGB), and the swapchain shows values as they are.
//
// In overlay mode the band's image is laid over a grey copy of a base image (visible or
// thermal), more opaque where the band is brighter, so its sources show in context.

layout(set = 0, binding = 0) uniform sampler2D rendered;
layout(set = 0, binding = 1) uniform sampler2D base;

layout(push_constant) uniform Constants {
    float overlay; // How opaque the brightest parts of the band are, 0 for no overlay.
} constants;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 out_color;

void main() {
    vec4 band = texture(rendered, uv);
    if (constants.overlay <= 0.0) {
        out_color = band;
        return;
    }
    // Rec. 709 luma of the encoded values: good enough for a backdrop.
    float grey    = dot(texture(base, uv).rgb, vec3(0.2126, 0.7152, 0.0722));
    float opacity = constants.overlay * max(band.r, max(band.g, band.b));
    out_color     = vec4(mix(vec3(grey), band.rgb, opacity), 1.0);
}
