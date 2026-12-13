// Encodes a linear sRGB value with the sRGB transfer function, for display or for an
// 8-bit image file.
vec3 linear_to_srgb(vec3 linear) {
    vec3 clamped = clamp(linear, 0.0, 1.0);
    vec3 low     = clamped * 12.92;
    vec3 high    = 1.055 * pow(clamped, vec3(1.0 / 2.4)) - 0.055;
    return mix(high, low, lessThanEqual(clamped, vec3(0.0031308)));
}
