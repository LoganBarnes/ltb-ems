// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/band.hpp"
#include "ltb/ems/scene.hpp"
#include "ltb/ems/spectral_data.hpp"

namespace ltb::ems
{

/// \brief Clear-sky daylight from the ASTM G173-03 reference spectra, with the sun in
///        `direction_to_sun`.
///
/// The sun's irradiance is G173's direct normal (plus circumsolar) spectrum. The sky is
/// modeled as isotropic, with the radiance that gives G173's diffuse irradiance on its tilted
/// surface: global minus direct (the sun is 11.19 degrees from that surface's normal), over
/// the solid angle of sky that surface sees, pi (1 + cos 37 deg) / 2. Light reflected from the
/// ground into that surface is ignored. Real skies are brighter near the sun and the horizon.
[[nodiscard( "Const computation" )]]
auto daylight( StandardSpectra const& spectra, glm::vec3 direction_to_sun ) -> Lighting;

/// \brief Daylight in `band`, with the sun in `direction_to_sun`:
///
/// - Near ultraviolet, visible and near infrared: `daylight` (ASTM G173, 280-4000 nm).
/// - X-ray: none (the atmosphere absorbs it).
/// - Thermal infrared, microwave and radio: the sun as a 5772 K blackbody over its disk, and
///   the sky as a blackbody at a temperature that gives roughly its brightness in the band:
///   a clear sky in the 8-14 um window emits about half as much as a blackbody at air
///   temperature (Berdahl and Fromberg, Solar Energy 29, 299 (1982)); at 2.45 GHz the sky is
///   a few kelvin (cosmic background and oxygen, ITU-R P.372); at 100 MHz the galaxy makes it
///   about 1000 K (ITU-R P.372). The sun really is brighter at radio wavelengths than a 5772
///   K blackbody (its corona), but still far fainter than the FM tower.
[[nodiscard( "Const computation" )]]
auto band_daylight( StandardSpectra const& spectra, Band const& band, glm::vec3 direction_to_sun )
    -> Lighting;

/// \brief Blackbody spectral radiance (Planck's law), W m^-2 sr^-1 nm^-1. Zero for
///        temperatures of 0 K or less. Must match `planck_radiance` in `spectra.glsl`.
[[nodiscard( "Const computation" )]]
auto planck_radiance_w_m2_sr_nm( float64 wavelength_nm, float64 temperature_k ) -> float64;

/// \brief Blackbody radiance at `temperature_k` over `grid`, times `factor`.
[[nodiscard( "Const computation" )]]
auto blackbody_spectrum( SpectralGrid const& grid, float32 temperature_k, float32 factor = 1.0F )
    -> Spectrum;

/// \brief The Sun's effective temperature, K (IAU 2015 Resolution B3).
inline constexpr auto sun_temperature_k = 5772.0F;

/// \brief The solid angle of the Sun's disk seen from Earth (0.533 degrees across), sr.
///        Must match `scene.rgen`.
inline constexpr auto sun_solid_angle_sr = 6.798e-5F;

/// \brief A sky whose radiance has the shape of `spectrum` and the given luminance in cd m^-2,
///        and no sun. For lighting tests (e.g. a uniform D65 sky).
[[nodiscard( "Const computation" )]]
auto uniform_sky(
    Spectrum const&               spectrum,
    ColorMatchingFunctions const& cmfs,
    float32                       luminance_cd_m2
) -> Lighting;

/// \brief Spectral radiance (W m^-2 sr^-1 nm^-1) with the shape of `spectrum` and the given
///        luminance in cd m^-2. For emitters: e.g. a fluorescent tube is CIE FL2 at about
///        10^4 cd m^-2.
[[nodiscard( "Const computation" )]]
auto radiance_with_luminance(
    Spectrum const&               spectrum,
    ColorMatchingFunctions const& cmfs,
    float32                       luminance_cd_m2
) -> Spectrum;

/// \brief The luminance of `radiance_w_m2_sr_nm`, in cd m^-2: 683 lm/W times its integral
///        against the y-bar color matching function over `visible_grid`.
[[nodiscard( "Const computation" )]]
auto luminance_cd_m2( Spectrum const& radiance_w_m2_sr_nm, ColorMatchingFunctions const& cmfs )
    -> float32;

/// \brief The maximum luminous efficacy of radiation, lm W^-1 (the SI definition of the
///        candela, at 555 nm). Must match `spectra.glsl`.
inline constexpr auto luminous_efficacy_lm_w = 683.0F;

} // namespace ltb::ems
