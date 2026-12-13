// The scene's records, which match the structs in `ltb/ems/scene.hpp` byte for byte.

// Where an instance's mesh starts in the packed position and index arrays.
struct InstanceRecord {
    uint base_vertex;
    uint first_index;
    uint material;
    uint padding;
};

struct MaterialRecord {
    vec4 albedo_reflectivity; // RGB albedo, and the reflectivity in w.
};
