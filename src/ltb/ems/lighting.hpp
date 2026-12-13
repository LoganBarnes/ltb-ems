// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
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
