// What a ray reports back to the ray generation shader.
struct RayPayload {
    bool  hit;
    vec3  position;     // Where the ray hit (world space).
    vec3  normal;       // The surface normal there, facing the ray's origin.
    vec3  color;        // The surface's color, or the sky's if nothing was hit.
    float reflectivity; // 0 (matte) to 1 (mirror).
};
