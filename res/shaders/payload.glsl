// What a ray reports back to the ray generation shader.
struct RayPayload {
    vec3  position; // Where the ray hit (world space).
    float distance; // How far the ray went before it hit.
    vec3  normal;   // The surface normal there, facing the ray's origin.
    uint  material; // The index of the surface's material.
    bool  hit;      // False if the ray left the scene.
    bool  entering; // True if the ray hit the outside of the surface (meshes wind outward).
};
