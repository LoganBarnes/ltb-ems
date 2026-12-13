#version 450

// Draws the rendered image over the whole window. The image is already encoded for
// display (sRGB), and the swapchain shows values as they are.

layout(set = 0, binding = 0) uniform sampler2D rendered;

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 out_color;

void main() {
    out_color = texture(rendered, uv);
}
