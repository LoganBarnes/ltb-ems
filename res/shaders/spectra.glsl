// Spectra tabulated at the band's 401 wavelengths (`ltb::ems::band_grid`, described by the
// lighting record's grid fields), packed one after another in `ltb::ems::PackedSpectrum`
// order. Include after declaring `float spectra[]` and `LightingRecord lighting`.

const uint samples_per_spectrum = 401; // `ltb::ems::band_sample_count`.

// `ltb::ems::PackedSpectrum`: the sensor's channels come first.
const uint channel0_spectrum    = 0;
const uint channel1_spectrum    = 1;
const uint channel2_spectrum    = 2;
const uint wavelength_cdf_table = 5;
const uint airy_radius_table    = 6;

// `LightingRecord::grid_flags`.
const uint logarithmic_grid_flag = 1;
const uint cie_xyz_flag          = 2;

// Where `wavelength_nm` falls on the band's grid, from 0 (the first wavelength) to 400 (the
// last).
float grid_position(float wavelength_nm) {
    float position = (lighting.grid_flags & logarithmic_grid_flag) != 0
        ? log2(wavelength_nm / lighting.grid_first_nm) / lighting.grid_step
        : (wavelength_nm - lighting.grid_first_nm) / lighting.grid_step;
    return clamp(position, 0.0, float(samples_per_spectrum - 1));
}

// The wavelength at `position` on the band's grid.
float grid_wavelength(float position) {
    return (lighting.grid_flags & logarithmic_grid_flag) != 0
        ? lighting.grid_first_nm * exp2(position * lighting.grid_step)
        : lighting.grid_first_nm + position * lighting.grid_step;
}

// How many nanometers one step along the grid spans at `position`.
float grid_step_nm(float position) {
    return (lighting.grid_flags & logarithmic_grid_flag) != 0
        ? grid_wavelength(position) * 0.69314718 * lighting.grid_step
        : lighting.grid_step;
}

// Packed table `table` at `position` (0 to 400), linearly interpolated.
float table_value(uint table, float position) {
    uint  lower    = min(uint(position), samples_per_spectrum - 2);
    float fraction = position - float(lower);
    uint  base     = table * samples_per_spectrum + lower;
    return mix(spectra[base], spectra[base + 1], fraction);
}

// The value of packed spectrum `spectrum` at `wavelength_nm`.
float spectrum_value(uint spectrum, float wavelength_nm) {
    return table_value(spectrum, grid_position(wavelength_nm));
}

vec4 spectrum_values(uint spectrum, vec4 wavelengths_nm) {
    return vec4(
        spectrum_value(spectrum, wavelengths_nm.x),
        spectrum_value(spectrum, wavelengths_nm.y),
        spectrum_value(spectrum, wavelengths_nm.z),
        spectrum_value(spectrum, wavelengths_nm.w)
    );
}

// A grid position picked with the tabulated density (`WavelengthCdfTable`) from the uniform
// random number `random`, and its density per unit of position.
float sample_grid_position(float random, out float density) {
    uint base = wavelength_cdf_table * samples_per_spectrum;
    // The last interval whose cumulative probability starts at or below `random`.
    uint low  = 0;
    uint high = samples_per_spectrum - 2;
    while (low < high) {
        uint middle = (low + high + 1) / 2;
        if (spectra[base + middle] <= random) {
            low = middle;
        } else {
            high = middle - 1;
        }
    }
    float start = spectra[base + low];
    density     = max(spectra[base + low + 1] - start, 1e-12);
    return min(float(low) + (random - start) / density, float(samples_per_spectrum - 1));
}

// Hero wavelength sampling (Wilkie et al., "Hero Wavelength Spectral Sampling", EGSR 2014):
// four evenly spaced random numbers from `random`, each turned into a wavelength by the
// band's sampling table. `density_nm` is each wavelength's probability density per nm.
vec4 hero_wavelengths(float random, out vec4 density_nm) {
    vec4 wavelengths_nm;
    for (int index = 0; index < 4; ++index) {
        float density;
        float position          = sample_grid_position(fract(random + 0.25 * float(index)), density);
        wavelengths_nm[index]   = grid_wavelength(position);
        density_nm[index]       = density / grid_step_nm(position);
    }
    return wavelengths_nm;
}

// The sensor's channels (cd m^-2 for visible light's CIE XYZ, else W m^-2 sr^-1) estimated
// from spectral radiance (W m^-2 sr^-1 nm^-1) carried at hero wavelengths.
vec3 radiance_to_channels(vec4 radiance, vec4 wavelengths_nm, vec4 density_nm) {
    // Monte Carlo: the average over the four wavelengths, each divided by its density.
    vec4 weighted = radiance / (4.0 * density_nm);
    vec3 channels = vec3(
        dot(weighted, spectrum_values(channel0_spectrum, wavelengths_nm)),
        dot(weighted, spectrum_values(channel1_spectrum, wavelengths_nm)),
        dot(weighted, spectrum_values(channel2_spectrum, wavelengths_nm))
    );
    return lighting.display_scale * channels;
}

// Blackbody spectral radiance (Planck's law), W m^-2 sr^-1 nm^-1. Matches
// `ltb::ems::planck_radiance_w_m2_sr_nm`.
float planck_radiance(float wavelength_nm, float temperature_k) {
    if (temperature_k <= 0.0) {
        return 0.0;
    }
    float wavelength_m = wavelength_nm * 1e-9;
    float x            = 1.438776877e-2 / (wavelength_m * temperature_k); // h c / (lambda k T)
    if (x > 80.0) {
        return 0.0; // Below float precision (and avoids overflow).
    }
    float denominator = x < 1e-3 ? x * (1.0 + 0.5 * x) : exp(x) - 1.0;
    // 2 h c^2 / lambda^5 per meter of wavelength, as two factors so neither overflows.
    float per_m = (1.191042972e-16 / (wavelength_m * wavelength_m * wavelength_m)) / (wavelength_m * wavelength_m * denominator);
    return per_m * 1e-9;
}

vec4 planck_radiances(vec4 wavelengths_nm, float temperature_k) {
    return vec4(
        planck_radiance(wavelengths_nm.x, temperature_k),
        planck_radiance(wavelengths_nm.y, temperature_k),
        planck_radiance(wavelengths_nm.z, temperature_k),
        planck_radiance(wavelengths_nm.w, temperature_k)
    );
}
