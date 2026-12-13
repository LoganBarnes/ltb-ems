// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/lighting.hpp"

// external
#include <glm/gtc/constants.hpp>

// standard
#include <algorithm>
#include <cmath>
#include <ranges>

namespace ltb::ems
{
namespace
{

/// \brief The angle between the sun and the normal of G173's tilted surface: the sun is
///        48.19 degrees from zenith and the surface is tilted 37 degrees towards it.
constexpr auto g173_incidence_degrees = 48.19F - 37.0F;
constexpr auto g173_tilt_degrees      = 37.0F;

/// \brief Isotropic sky radiance from G173's global and direct values at one wavelength.
struct G173SkyRadiance
{
    float32 direct_weight;
    float32 sky_solid_angle_sr;

    auto operator( )( float32 const global, float32 const direct ) const -> float32
    {
        return std::max( 0.0F, global - ( direct * direct_weight ) ) / sky_solid_angle_sr;
    }
};

/// \brief The sun as a blackbody at its effective temperature, over its disk.
auto blackbody_sun( SpectralGrid const& grid, glm::vec3 const direction_to_sun ) -> Sun
{
    return {
        .direction_to_sun   = direction_to_sun,
        .irradiance_w_m2_nm = blackbody_spectrum( grid, sun_temperature_k, sun_solid_angle_sr ),
    };
}

} // namespace

auto daylight( StandardSpectra const& spectra, glm::vec3 const direction_to_sun ) -> Lighting
{
    auto const& global = spectra.solar_global_tilt_w_m2_nm;
    auto const& direct = spectra.solar_direct_w_m2_nm;

    auto const to_radiance = G173SkyRadiance{
        .direct_weight = std::cos( glm::radians( g173_incidence_degrees ) ),
        .sky_solid_angle_sr
        = glm::pi< float32 >( ) * ( 1.0F + std::cos( glm::radians( g173_tilt_degrees ) ) ) * 0.5F,
    };

    // Both G173 spectra share their wavelengths.
    auto sky = Spectrum{
        .wavelengths_nm = global.wavelengths_nm,
        .values         = std::views::zip_transform( to_radiance, global.values, direct.values )
                | std::ranges::to< std::vector >( ),
    };

    return {
        .sun = Sun{ .direction_to_sun = direction_to_sun, .irradiance_w_m2_nm = direct },
        .sky_radiance_w_m2_sr_nm = std::move( sky ),
    };
}

auto band_daylight(
    StandardSpectra const& spectra,
    Band const&            band,
    glm::vec3 const        direction_to_sun
) -> Lighting
{
    auto const grid = band_grid( band );

    // Clear-sky brightness temperatures and emissivities, see the declaration.
    constexpr auto thermal_sky_emissivity = 0.5F;
    constexpr auto air_temperature_k      = 288.0F;
    constexpr auto microwave_sky_k        = 5.0F;
    constexpr auto radio_sky_k            = 1000.0F;

    switch ( band.id )
    {
        using enum BandId;
        case XRay:
            return {
                .sun = Sun{
                    .direction_to_sun   = direction_to_sun,
                    .irradiance_w_m2_nm = constant_spectrum( 0.0F )
                }
            };
        case NearUltraviolet:
        case Visible:
        case NearInfrared: {
            auto lighting = daylight( spectra, direction_to_sun );
            lighting.sun->irradiance_w_m2_nm
                = zero_outside( std::move( lighting.sun->irradiance_w_m2_nm ) );
            lighting.sky_radiance_w_m2_sr_nm
                = zero_outside( std::move( lighting.sky_radiance_w_m2_sr_nm ) );
            return lighting;
        }
        case ThermalInfrared:
            return {
                .sun = blackbody_sun( grid, direction_to_sun ),
                .sky_radiance_w_m2_sr_nm
                = blackbody_spectrum( grid, air_temperature_k, thermal_sky_emissivity ),
            };
        case Microwave:
            return {
                .sun                     = blackbody_sun( grid, direction_to_sun ),
                .sky_radiance_w_m2_sr_nm = blackbody_spectrum( grid, microwave_sky_k )
            };
        case Radio:
            return {
                .sun                     = blackbody_sun( grid, direction_to_sun ),
                .sky_radiance_w_m2_sr_nm = blackbody_spectrum( grid, radio_sky_k )
            };
    }
    return { };
}

auto planck_radiance_w_m2_sr_nm( float64 const wavelength_nm, float64 const temperature_k )
    -> float64
{
    // CODATA (exact in the SI since 2019): 2 h c^2 and h c / k.
    constexpr auto two_h_c2 = 1.191042972e-16; // W m^2 sr^-1
    constexpr auto h_c_k    = 1.438776877e-2; // m K
    if ( temperature_k <= 0.0 )
    {
        return 0.0;
    }
    auto const wavelength_m = wavelength_nm * 1e-9;
    auto const x            = h_c_k / ( wavelength_m * temperature_k );
    if ( x > 700.0 )
    {
        return 0.0;
    }
    // Per meter of wavelength, then per nanometer.
    return two_h_c2 / ( std::pow( wavelength_m, 5.0 ) * std::expm1( x ) ) * 1e-9;
}

auto blackbody_spectrum(
    SpectralGrid const& grid,
    float32 const       temperature_k,
    float32 const       factor
) -> Spectrum
{
    auto spectrum = Spectrum{ };
    for ( auto index = 0U; index < grid.count; ++index )
    {
        auto const wavelength = grid.wavelength_nm( index );
        spectrum.wavelengths_nm.push_back( wavelength );
        spectrum.values.push_back(
            static_cast< float32 >(
                static_cast< float64 >( factor )
                * planck_radiance_w_m2_sr_nm( wavelength, temperature_k )
            )
        );
    }
    return spectrum;
}

auto luminance_cd_m2( Spectrum const& radiance_w_m2_sr_nm, ColorMatchingFunctions const& cmfs )
    -> float32
{
    return luminous_efficacy_lm_w
         * integrate_product( radiance_w_m2_sr_nm, cmfs.y_bar, visible_grid );
}

auto uniform_sky(
    Spectrum const&               spectrum,
    ColorMatchingFunctions const& cmfs,
    float32 const                 luminance
) -> Lighting
{
    return { .sky_radiance_w_m2_sr_nm = radiance_with_luminance( spectrum, cmfs, luminance ) };
}

auto radiance_with_luminance(
    Spectrum const&               spectrum,
    ColorMatchingFunctions const& cmfs,
    float32 const                 luminance
) -> Spectrum
{
    return scaled( spectrum, luminance / luminance_cd_m2( spectrum, cmfs ) );
}

} // namespace ltb::ems
