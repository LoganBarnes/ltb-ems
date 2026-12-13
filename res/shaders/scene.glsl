// The scene's records, which match the structs in `ltb/ems/scene.hpp` byte for byte.

// Where an instance's mesh starts in the packed position and index arrays.
struct InstanceRecord {
    uint base_vertex;
    uint first_index;
    uint material;
    uint padding;
};

struct MaterialRecord {
    uint  albedo_spectrum; // Index in the packed spectra.
    float reflectivity;    // The fraction of reflections that are mirror-like.
    uint  padding0;
    uint  padding1;
};

struct LightingRecord {
    vec4 direction_to_sun; // Normalized, and 1 in w if there is a sun.
    uint sun_spectrum;     // Index in the packed spectra (W m^-2 nm^-1).
    uint sky_spectrum;     // Index in the packed spectra (W m^-2 sr^-1 nm^-1).
    uint padding0;
    uint padding1;
};
