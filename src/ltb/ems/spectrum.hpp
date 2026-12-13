// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/utils/result.hpp"
#include "ltb/utils/types.hpp"

// standard
#include <string_view>
#include <vector>

namespace ltb::ems
{

/// \brief A quantity that depends on wavelength, tabulated at increasing wavelengths and
///        linearly interpolated between them. Outside the table it keeps its end values.
///
/// What the values mean (reflectance, spectral radiance in W m^-2 sr^-1 nm^-1, ...) is up
/// to whoever holds the spectrum, and should be in its name.
struct Spectrum
{
    std::vector< float32 > wavelengths_nm = { };
    std::vector< float32 > values         = { };
};

/// \brief The same value at every wavelength.
[[nodiscard( "Const computation" )]]
auto constant_spectrum( float32 value ) -> Spectrum;

/// \brief Every value multiplied by `factor`.
[[nodiscard( "Const computation" )]]
auto scaled( Spectrum spectrum, float32 factor ) -> Spectrum;

/// \brief Checks that `spectrum` has values, one per wavelength, at strictly increasing
///        wavelengths. `name` says which spectrum in the error.
auto validate_spectrum( Spectrum const& spectrum, std::string_view name ) -> utils::Result< void >;

/// \brief The spectrum's value at `wavelength_nm` (it must pass `validate_spectrum`).
[[nodiscard( "Const computation" )]]
auto evaluate( Spectrum const& spectrum, float32 wavelength_nm ) -> float32;

/// \brief Evenly spaced wavelengths.
struct SpectralGrid
{
    float32 first_nm = 0.0F;
    float32 step_nm  = 1.0F;
    uint32  count    = 0U;

    [[nodiscard( "Const computation" )]]
    constexpr auto wavelength_nm( uint32 const index ) const -> float32
    {
        return first_nm + ( step_nm * static_cast< float32 >( index ) );
    }

    [[nodiscard( "Const computation" )]]
    constexpr auto last_nm( ) const -> float32
    {
        return wavelength_nm( count - 1U );
    }
};

/// \brief The wavelengths the renderer samples visible light at: 380 nm to 780 nm every
///        nanometer. Must match `spectra.glsl`.
inline constexpr auto visible_grid
    = SpectralGrid{ .first_nm = 380.0F, .step_nm = 1.0F, .count = 401U };

/// \brief The spectrum's value at each of the grid's wavelengths.
[[nodiscard( "Const computation" )]]
auto sample( Spectrum const& spectrum, SpectralGrid const& grid ) -> std::vector< float32 >;

/// \brief The integral over the grid's range of the product of two spectra (in the product
///        of their units times nanometers), with the trapezoid rule at the grid's wavelengths.
[[nodiscard( "Const computation" )]]
auto integrate_product( Spectrum const& a, Spectrum const& b, SpectralGrid const& grid ) -> float32;

} // namespace ltb::ems
