// Spectra sampled every nanometer from 380 nm to 780 nm (`ltb::ems::visible_grid`), packed
// one after another. Include after declaring `float spectra[]`.

const float first_wavelength_nm  = 380.0;
const float wavelength_range_nm  = 400.0;
const uint  samples_per_spectrum = 401;

// `ltb::ems::PackedSpectrum`: the color matching functions come first.
const uint x_bar_spectrum = 0;
const uint y_bar_spectrum = 1;
const uint z_bar_spectrum = 2;

// lm W^-1 (`ltb::ems::luminous_efficacy_lm_w`).
const float luminous_efficacy = 683.0;

// The value of packed spectrum `spectrum` at `wavelength_nm`, linearly interpolated.
float spectrum_value(uint spectrum, float wavelength_nm) {
    float position = clamp(wavelength_nm - first_wavelength_nm, 0.0, wavelength_range_nm);
    uint  lower    = min(uint(position), samples_per_spectrum - 2);
    float fraction = position - float(lower);
    uint  base     = spectrum * samples_per_spectrum + lower;
    return mix(spectra[base], spectra[base + 1], fraction);
}

vec4 spectrum_values(uint spectrum, vec4 wavelengths_nm) {
    return vec4(
        spectrum_value(spectrum, wavelengths_nm.x),
        spectrum_value(spectrum, wavelengths_nm.y),
        spectrum_value(spectrum, wavelengths_nm.z),
        spectrum_value(spectrum, wavelengths_nm.w)
    );
}

// Hero wavelength sampling (Wilkie et al., "Hero Wavelength Spectral Sampling", EGSR 2014):
// one uniformly random wavelength and three more evenly spaced around the range from it.
// Each has a density of 1 / wavelength_range_nm.
vec4 hero_wavelengths(float random) {
    vec4 offsets = (random + vec4(0.0, 0.25, 0.5, 0.75)) * wavelength_range_nm;
    return first_wavelength_nm + mod(offsets, wavelength_range_nm);
}

// The CIE XYZ (cd m^-2) estimated from spectral radiance (W m^-2 sr^-1 nm^-1) carried at
// hero wavelengths.
vec3 radiance_to_xyz(vec4 radiance, vec4 wavelengths_nm) {
    vec3 xyz = vec3(
        dot(radiance, spectrum_values(x_bar_spectrum, wavelengths_nm)),
        dot(radiance, spectrum_values(y_bar_spectrum, wavelengths_nm)),
        dot(radiance, spectrum_values(z_bar_spectrum, wavelengths_nm))
    );
    // Monte Carlo: the average over the four wavelengths, divided by their density.
    return luminous_efficacy * xyz * (wavelength_range_nm / 4.0);
}
