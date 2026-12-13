// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/spectrum.hpp"

// external
#include <glm/vec3.hpp>

namespace ltb::ems
{

/// \brief The coefficients of a Sellmeier equation for a refractive index:
///        n^2 = 1 + sum_i B_i lambda^2 / (lambda^2 - C_i), with lambda in micrometers.
struct SellmeierCoefficients
{
    glm::vec3 b     = { };
    glm::vec3 c_um2 = { };
};

/// \brief SCHOTT N-BK7, a common borosilicate crown glass (n_d = 1.5168). SCHOTT optical
///        glass data sheet.
inline constexpr auto schott_n_bk7 = SellmeierCoefficients{
    .b     = { 1.03961212F, 0.231792344F, 1.01046945F },
    .c_um2 = { 0.00600069867F, 0.0200179144F, 103.560653F },
};

/// \brief SCHOTT SF11, a dense flint glass with strong dispersion (n_d = 1.7847). SCHOTT
///        optical glass data sheet.
inline constexpr auto schott_sf11 = SellmeierCoefficients{
    .b     = { 1.73759695F, 0.313747346F, 1.89878101F },
    .c_um2 = { 0.013188707F, 0.0623068142F, 155.23629F },
};

/// \brief The refractive index the Sellmeier equation gives at `wavelength_nm`.
[[nodiscard( "Const computation" )]]
auto sellmeier_ior( SellmeierCoefficients const& coefficients, float32 wavelength_nm ) -> float32;

/// \brief The Sellmeier refractive index tabulated over `visible_grid`.
[[nodiscard( "Const computation" )]]
auto sellmeier_ior( SellmeierCoefficients const& coefficients ) -> Spectrum;

/// \brief The fraction of unpolarized light reflected where a medium with refractive index
///        `eta_outside` meets one with `eta_inside`, arriving at `cos_incident` to the normal
///        from outside. 1 under total internal reflection. Must match `optics.glsl`.
[[nodiscard( "Const computation" )]]
auto fresnel_dielectric( float32 cos_incident, float32 eta_outside, float32 eta_inside ) -> float32;

/// \brief The fraction of unpolarized light a conductor with complex refractive index
///        `n + ik` reflects, arriving from vacuum (or air) at `cos_incident` to the normal.
///        Must match `optics.glsl`.
[[nodiscard( "Const computation" )]]
auto fresnel_conductor( float32 cos_incident, float32 n, float32 k ) -> float32;

} // namespace ltb::ems
