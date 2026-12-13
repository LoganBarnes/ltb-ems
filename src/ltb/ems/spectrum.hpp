// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/utils/result.hpp"
#include "ltb/utils/types.hpp"

// standard
#include <cmath>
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

/// \brief `spectrum`, but zero outside its table instead of keeping its end values: for
///        spectra only known (and only nonzero) over a range, such as a lamp's emission.
[[nodiscard( "Const computation" )]]
auto zero_outside( Spectrum spectrum ) -> Spectrum;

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

/// \brief Evenly spaced wavelengths: linearly (every `step_nm`) or, when `log2_step` is
///        positive, logarithmically (each `2^log2_step` times the one before).
struct SpectralGrid
{
    float32 first_nm  = 0.0F;
    float32 step_nm   = 1.0F;
    uint32  count     = 0U;
    float32 log2_step = 0.0F;

    [[nodiscard( "Const computation" )]]
    auto logarithmic( ) const -> bool
    {
        return log2_step > 0.0F;
    }

    [[nodiscard( "Const computation" )]]
    auto wavelength_nm( uint32 const index ) const -> float32
    {
        return logarithmic( ) ? first_nm * std::exp2( log2_step * static_cast< float32 >( index ) )
                              : first_nm + ( step_nm * static_cast< float32 >( index ) );
    }

    [[nodiscard( "Const computation" )]]
    auto last_nm( ) const -> float32
    {
        return wavelength_nm( count - 1U );
    }
};

/// \brief `count` wavelengths from `first_nm` to `last_nm`, linearly spaced.
[[nodiscard( "Const computation" )]]
auto linear_grid( float32 first_nm, float32 last_nm, uint32 count ) -> SpectralGrid;

/// \brief `count` wavelengths from `first_nm` to `last_nm`, logarithmically spaced.
[[nodiscard( "Const computation" )]]
auto log_grid( float32 first_nm, float32 last_nm, uint32 count ) -> SpectralGrid;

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
