// CIE XYZ to linear sRGB (IEC 61966-2-1, D65 white). GLSL matrices are column-major, so
// this is the transpose of the matrix as usually written.
const mat3 xyz_to_linear_srgb = mat3(
     3.2406, -0.9689,  0.0557,
    -1.5372,  1.8758, -0.2040,
    -0.4986,  0.0415,  1.0570
);

// Encodes a linear sRGB value with the sRGB transfer function, for display or for an
// 8-bit image file.
vec3 linear_to_srgb(vec3 linear) {
    vec3 clamped = clamp(linear, 0.0, 1.0);
    vec3 low     = clamped * 12.92;
    vec3 high    = 1.055 * pow(clamped, vec3(1.0 / 2.4)) - 0.055;
    return mix(high, low, lessThanEqual(clamped, vec3(0.0031308)));
}
