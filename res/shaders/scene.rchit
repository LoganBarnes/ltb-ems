#version 460
#extension GL_EXT_ray_tracing : require
#extension GL_GOOGLE_include_directive : require

#include "payload.glsl"
#include "scene.glsl"

// Describes the surface a ray hit: the instance's record says where its mesh is in the
// packed arrays and which material it uses.

layout(set = 0, binding = 3) readonly buffer Positions {
    float positions[]; // x, y, z for each vertex.
};
layout(set = 0, binding = 4) readonly buffer Indices {
    uint indices[]; // Three for each triangle, relative to the mesh's first vertex.
};
layout(set = 0, binding = 5) readonly buffer Instances {
    InstanceRecord instances[]; // Indexed by the instance's custom index.
};
layout(set = 0, binding = 6) readonly buffer Materials {
    MaterialRecord materials[];
};

layout(location = 0) rayPayloadInEXT RayPayload payload;

vec3 vertex_position(InstanceRecord instance, uint triangle_corner) {
    uint vertex = instance.base_vertex + indices[instance.first_index + 3 * gl_PrimitiveID + triangle_corner];
    return vec3(positions[3 * vertex], positions[3 * vertex + 1], positions[3 * vertex + 2]);
}

void main() {
    InstanceRecord instance = instances[gl_InstanceCustomIndexEXT];
    MaterialRecord material = materials[instance.material];

    vec3 p0 = vertex_position(instance, 0);
    vec3 p1 = vertex_position(instance, 1);
    vec3 p2 = vertex_position(instance, 2);

    // Normals are transformed by the inverse transpose of the instance's matrix.
    vec3 object_normal = cross(p1 - p0, p2 - p0);
    vec3 normal        = normalize((object_normal * gl_WorldToObjectEXT).xyz);
    if (dot(normal, gl_WorldRayDirectionEXT) > 0.0) {
        normal = -normal;
    }

    payload.hit          = true;
    payload.distance     = gl_HitTEXT;
    payload.position     = gl_WorldRayOriginEXT + gl_WorldRayDirectionEXT * gl_HitTEXT;
    payload.normal       = normal;
    payload.albedo       = material.albedo_reflectivity.rgb;
    payload.reflectivity = material.albedo_reflectivity.w;
}
