// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/sources.hpp"

// standard
#include <algorithm>
#include <array>
#include <cmath>

namespace ltb::ems
{
namespace
{

constexpr auto hc_kev_nm   = 1.239842; // Photon energy times wavelength.
constexpr auto light_speed = 299792458.0; // m/s
constexpr auto fwhm_sigmas = 2.354820045; // FWHM of a Gaussian over its standard deviation.

/// \brief A tungsten K line: energy (keV) and relative intensity.
struct XRayLine
{
    float64 energy_kev;
    float64 intensity;
};

constexpr auto tungsten_k_lines = std::array{
    XRayLine{ 57.98, 0.58 },
    XRayLine{ 59.32, 1.0 },
    XRayLine{ 67.24, 0.33 },
};
constexpr auto tungsten_k_edge_kev = 69.525;
constexpr auto k_line_fraction     = 0.1;
constexpr auto k_line_sigma_kev    = 0.3;

/// \brief Scales `spectrum` to unit integral.
auto normalized( Spectrum spectrum ) -> Spectrum
{
    auto const total = integral( spectrum );
    return total > 0.0 ? scaled( std::move( spectrum ), static_cast< float32 >( 1.0 / total ) )
                       : spectrum;
}

auto gaussian( float64 const x, float64 const sigma ) -> float64
{
    return std::exp( -0.5 * ( x / sigma ) * ( x / sigma ) );
}

} // namespace

auto integral( Spectrum const& spectrum ) -> float64
{
    auto sum = 0.0;
    for ( auto index = 1UZ; index < spectrum.values.size( ); ++index )
    {
        sum += 0.5
             * ( static_cast< float64 >( spectrum.values[ index - 1UZ ] )
                 + static_cast< float64 >( spectrum.values[ index ] ) )
             * ( static_cast< float64 >( spectrum.wavelengths_nm[ index ] )
                 - static_cast< float64 >( spectrum.wavelengths_nm[ index - 1UZ ] ) );
    }
    return sum;
}

auto xray_tube_spectrum(
    float32 const   peak_kv,
    Spectrum const& filter_absorption_per_m,
    float32 const   filter_thickness_m
) -> Spectrum
{
    constexpr auto step_kev   = 0.05;
    constexpr auto lowest_kev = 1.0;
    auto const     peak       = static_cast< float64 >( peak_kv );

    // Per unit energy first: bremsstrahlung, then the lines scaled to their share.
    auto energies = std::vector< float64 >{ };
    for ( auto energy = lowest_kev; energy < peak; energy += step_kev )
    {
        energies.push_back( energy );
    }
    auto bremsstrahlung = std::vector< float64 >( energies.size( ) );
    auto lines          = std::vector< float64 >( energies.size( ), 0.0 );
    auto brems_total    = 0.0;
    auto lines_total    = 0.0;
    for ( auto index = 0UZ; index < energies.size( ); ++index )
    {
        bremsstrahlung[ index ] = peak - energies[ index ];
        brems_total += bremsstrahlung[ index ];
        if ( peak > tungsten_k_edge_kev )
        {
            for ( auto const& line : tungsten_k_lines )
            {
                lines[ index ] += line.intensity
                                * gaussian( energies[ index ] - line.energy_kev, k_line_sigma_kev );
            }
            lines_total += lines[ index ];
        }
    }
    auto const line_scale = lines_total > 0.0 ? ( k_line_fraction / ( 1.0 - k_line_fraction ) )
                                                    * brems_total / lines_total
                                              : 0.0;

    // Per unit wavelength (|dE/dlambda| = hc / lambda^2), filtered, in increasing wavelength.
    auto spectrum = Spectrum{ };
    for ( auto index = energies.size( ); index-- > 0UZ; )
    {
        auto const wavelength   = hc_kev_nm / energies[ index ];
        auto const per_energy   = bremsstrahlung[ index ] + ( line_scale * lines[ index ] );
        auto const transmission = std::exp(
            -static_cast< float64 >(
                evaluate( filter_absorption_per_m, static_cast< float32 >( wavelength ) )
            )
            * static_cast< float64 >( filter_thickness_m )
        );
        spectrum.wavelengths_nm.push_back( static_cast< float32 >( wavelength ) );
        spectrum.values.push_back(
            static_cast< float32 >(
                per_energy * hc_kev_nm / ( wavelength * wavelength ) * transmission
            )
        );
    }
    return zero_outside( normalized( std::move( spectrum ) ) );
}

auto line_spectrum( float64 const frequency_hz, float64 const bandwidth_hz ) -> Spectrum
{
    constexpr auto samples    = 201;
    constexpr auto half_width = 5.0; // Standard deviations.

    auto const center_nm = light_speed / frequency_hz * 1e9;
    auto const sigma_nm  = center_nm * ( bandwidth_hz / frequency_hz ) / fwhm_sigmas;

    auto spectrum = Spectrum{ };
    for ( auto index = 0; index < samples; ++index )
    {
        auto const offset = sigma_nm * half_width * ( ( 2.0 * index / ( samples - 1 ) ) - 1.0 );
        spectrum.wavelengths_nm.push_back( static_cast< float32 >( center_nm + offset ) );
        spectrum.values.push_back( static_cast< float32 >( gaussian( offset, sigma_nm ) ) );
    }
    return zero_outside( normalized( std::move( spectrum ) ) );
}

} // namespace ltb::ems
