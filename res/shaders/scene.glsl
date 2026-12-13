// The scene's records, which match the structs in `ltb/ems/scene.hpp` byte for byte.

// Where an instance's mesh starts in the packed position and index arrays.
struct InstanceRecord {
    uint base_vertex;
    uint first_index;
    uint material;
    uint padding;
};

// Matches `ltb::ems::Surface`.
const uint diffuse_surface    = 0;
const uint conductor_surface  = 1;
const uint dielectric_surface = 2;

// `MaterialRecord::flags`, matching `ltb::ems::dispersive_flag`.
const uint dispersive_flag = 1;

struct MaterialRecord {
    uint  surface;
    // Indices in the packed spectra.
    uint  albedo_spectrum;     // Diffuse reflectance.
    uint  ior_n_spectrum;      // Refractive index, real part.
    uint  ior_k_spectrum;      // Refractive index, imaginary part (conductors).
    uint  absorption_spectrum; // Absorption coefficient inside, m^-1 (dielectrics).
    uint  emission_spectrum;   // W m^-2 sr^-1 nm^-1.
    float roughness;           // GGX alpha.
    uint  flags;
    float temperature_k;       // Thermal emission (0 for none).
    float emitter_density_per_m2; // The probability per m^2 of sampling a point on it.
    uint  padding1;
    uint  padding2;
};

struct LightingRecord {
    vec4 direction_to_sun; // Normalized, and 1 in w if there is a sun.
    uint sun_spectrum;     // Index in the packed spectra (W m^-2 nm^-1).
    uint sky_spectrum;     // Index in the packed spectra (W m^-2 sr^-1 nm^-1).
    uint  emitter_count;   // How many emitting triangles there are to sample.
    uint  padding;
    float grid_first_nm;   // The band's first wavelength.
    float grid_step;       // nm, or log2 of the ratio for logarithmic grids.
    uint  grid_flags;      // `logarithmic_grid_flag`, `cie_xyz_flag` (spectra.glsl).
    float display_scale;   // Multiplies the sensor channels.
};

// An emitting triangle in world space (`ltb::ems::EmitterRecord`), counterclockwise seen
// from the side that emits.
struct EmitterRecord {
    vec4 p0_cdf;         // w: cumulative probability up to and including this one.
    vec4 p1_probability; // w: the probability of picking this one.
    vec4 p2_material;    // w: the material index.
};
