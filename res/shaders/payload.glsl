// What a ray reports back to the ray generation shader.
struct RayPayload {
    vec3  position;     // Where the ray hit (world space).
    float distance;     // How far the ray went before it hit.
    vec3  normal;       // The surface normal there, facing the ray's origin.
    float reflectivity; // The fraction of reflections that are mirror-like.
    vec3  albedo;       // The fraction of light the surface reflects, per RGB channel.
    bool  hit;          // False if the ray left the scene.
};
