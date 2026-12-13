#version 460
#extension GL_EXT_ray_tracing : require
#extension GL_GOOGLE_include_directive : require

#include "payload.glsl"

// Describes the surface a ray hit. Every instance in the test scene is the same box
// mesh, so the triangle that was hit is looked up in that mesh's buffers.

layout(set = 0, binding = 2) readonly buffer Positions {
    float positions[]; // x, y, z for each vertex.
};
layout(set = 0, binding = 3) readonly buffer Indices {
    uint indices[]; // Three for each triangle.
};

layout(location = 0) rayPayloadInEXT RayPayload payload;

vec3 vertex_position(uint triangle_corner) {
    uint vertex = indices[3 * gl_PrimitiveID + triangle_corner];
    return vec3(positions[3 * vertex], positions[3 * vertex + 1], positions[3 * vertex + 2]);
}

void main() {
    vec3 p0 = vertex_position(0);
    vec3 p1 = vertex_position(1);
    vec3 p2 = vertex_position(2);

    // Normals are transformed by the inverse transpose of the instance's matrix.
    vec3 object_normal = cross(p1 - p0, p2 - p0);
    vec3 normal        = normalize((object_normal * gl_WorldToObjectEXT).xyz);
    if (dot(normal, gl_WorldRayDirectionEXT) > 0.0) {
        normal = -normal;
    }

    payload.hit      = true;
    payload.position = gl_WorldRayOriginEXT + gl_WorldRayDirectionEXT * gl_HitTEXT;
    payload.normal   = normal;

    // The test scene gives the floor index 0, and every box its own index after that
    // (`ltb::ems::test_scene_instances`).
    if (gl_InstanceCustomIndexEXT == 0) {
        ivec2 tile           = ivec2(floor(payload.position.xy));
        bool  dark           = ((tile.x + tile.y) & 1) != 0;
        payload.color        = dark ? vec3(0.35) : vec3(0.85);
        payload.reflectivity = 0.35;
    } else {
        const vec3 palette[4] = vec3[](
            vec3(0.90, 0.25, 0.20),
            vec3(0.20, 0.65, 0.30),
            vec3(0.20, 0.40, 0.90),
            vec3(0.95, 0.85, 0.75)
        );
        int box              = gl_InstanceCustomIndexEXT - 1;
        payload.color        = palette[box % 4];
        // The last color is a mirror.
        payload.reflectivity = (box % 4 == 3) ? 0.9 : 0.0;
    }
}
