const float pi = 3.14159265358979;

// A rotation from a frame whose z axis is `normal` to world space: its columns are two
// axes perpendicular to the normal and the normal (Duff et al., "Building an Orthonormal
// Basis, Revisited", JCGT 2017). Its transpose goes back.
mat3 normal_frame(vec3 normal) {
    float sign_z  = normal.z >= 0.0 ? 1.0 : -1.0;
    float a       = -1.0 / (sign_z + normal.z);
    float b       = normal.x * normal.y * a;
    vec3  tangent = vec3(1.0 + sign_z * normal.x * normal.x * a, sign_z * b, -sign_z * normal.x);
    vec3  other   = vec3(b, sign_z + normal.y * normal.y * a, -normal.y);
    return mat3(tangent, other, normal);
}

// A direction around `normal` with a density proportional to its cosine with `normal`,
// from two uniform random numbers.
vec3 cosine_weighted_direction(vec3 normal, vec2 random) {
    float radius = sqrt(random.x);
    float angle  = 2.0 * pi * random.y;
    vec3  local  = vec3(radius * cos(angle), radius * sin(angle), sqrt(max(0.0, 1.0 - random.x)));
    return normalize(normal_frame(normal) * local);
}
