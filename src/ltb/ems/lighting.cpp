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
