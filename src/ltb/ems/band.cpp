// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/band.hpp"

// project
#include "ltb/ems/lighting.hpp"

// external
#include <glm/gtc/constants.hpp>

// standard
#include <algorithm>
#include <cmath>

namespace ltb::ems
{
namespace
{

/// \brief Wavelength in nm of a photon of `energy_kev` (hc = 1.239842 keV nm).
constexpr auto kev_to_nm( float32 const energy_kev ) -> float32
{
    return 1.239842F / energy_kev;
}

/// \brief Wavelength in nm of radiation at `frequency_hz` (c = 299792458 m/s).
constexpr auto hz_to_nm( float64 const frequency_hz ) -> float32
{
    return static_cast< float32 >( 299792458.0 / frequency_hz * 1e9 );
}

auto const all_bands = std::array{
    Band{
        .id           = BandId::XRay,
        .key          = "xray",
        .name         = "X-ray",
        .library_band = "X-ray",
        .first_nm     = kev_to_nm( 80.0F ),
        .last_nm      = kev_to_nm( 15.0F ),
        .logarithmic  = true,
        .description  = "15-80 keV, a diagnostic X-ray tube's range. Passes through soft "
                        "materials; lead and bone stop it.",
    },
    Band{
        .id           = BandId::NearUltraviolet,
        .key          = "uv",
        .name         = "Near ultraviolet",
        .library_band = "ultraviolet",
        .first_nm     = 350.0F,
        .last_nm      = 400.0F,
        .description  = "350-400 nm (UV-A), where the measured reflectances start.",
    },
    Band{
        .id           = BandId::Visible,
        .key          = "visible",
        .name         = "Visible",
        .library_band = "visible",
        .first_nm     = visible_grid.first_nm,
        .last_nm      = visible_grid.last_nm( ),
        .description  = "380-780 nm, as people see it (CIE 1931).",
    },
    Band{
        .id           = BandId::NearInfrared,
        .key          = "nir",
        .name         = "Near infrared",
        .library_band = "near infrared",
        .first_nm     = 780.0F,
        .last_nm      = 2500.0F,
        .logarithmic  = true,
        .description  = "0.78-2.5 um, reflected sunlight and lamplight.",
    },
    Band{
        .id           = BandId::ThermalInfrared,
        .key          = "thermal",
        .name         = "Thermal infrared",
        .library_band = "thermal infrared",
        .first_nm     = 8000.0F,
        .last_nm      = 14000.0F,
        .description  = "8-14 um, where things at room temperature glow. Glass is opaque.",
    },
    Band{
        .id           = BandId::Microwave,
        .key          = "microwave",
        .name         = "Microwave",
        .library_band = "microwave",
        .first_nm     = hz_to_nm( 2.5e9 ),
        .last_nm      = hz_to_nm( 2.4e9 ),
        .description  = "2.4-2.5 GHz, the band microwave ovens (and Wi-Fi) use. 12 cm "
                        "waves: very blurry.",
    },
    Band{
        .id           = BandId::Radio,
        .key          = "radio",
        .name         = "Radio (FM)",
        .library_band = "radio",
        .first_nm     = hz_to_nm( 108e6 ),
        .last_nm      = hz_to_nm( 88e6 ),
        .description  = "88-108 MHz, FM broadcasting. 3 m waves: a face-sized sensor can "
                        "only measure signal strength.",
    },
};

/// \brief 0 at `t` = 0 rising smoothly to 1 at `t` = 1 (half a cosine).
auto smooth_ramp( float32 const t ) -> float32
{
    return 0.5F - ( 0.5F * std::cos( glm::pi< float32 >( ) * std::clamp( t, 0.0F, 1.0F ) ) );
}

/// \brief One false-color channel: 1 over its third of the band, changing smoothly over a
///        sixth of the band around each boundary, where neighboring channels overlap and
///        sum to 1.
struct ChannelResponse
{
    float32 low; ///< Where the channel starts, in band coordinates (0 to 1).
    float32 high; ///< Where it ends.

    auto operator( )( float32 const position ) const -> float32
    {
        constexpr auto edge = 1.0F / 6.0F;
        return smooth_ramp( ( position - ( low - ( 0.5F * edge ) ) ) / edge )
             * smooth_ramp( ( ( high + ( 0.5F * edge ) ) - position ) / edge );
    }
};

} // namespace

auto bands( ) -> std::span< Band const >
{
    return all_bands;
}

auto band( BandId const id ) -> Band const&
{
    return all_bands[ static_cast< size_t >( id ) ];
}

auto find_band( std::string_view const key ) -> utils::Result< Band >
{
    auto const found = std::ranges::find( all_bands, key, &Band::key );
    if ( found == all_bands.end( ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "No band '{}' (use xray, uv, visible, nir, thermal, microwave or radio)",
            key
        );
    }
    return *found;
}

auto band_grid( Band const& band ) -> SpectralGrid
{
    if ( band.id == BandId::Visible )
    {
        return visible_grid;
    }
    return band.logarithmic ? log_grid( band.first_nm, band.last_nm, band_sample_count )
                            : linear_grid( band.first_nm, band.last_nm, band_sample_count );
}

auto center_wavelength_nm( Band const& band ) -> float32
{
    return std::sqrt( band.first_nm * band.last_nm );
}

auto visible_sensor( ColorMatchingFunctions const& cmfs ) -> Sensor
{
    return {
        .grid          = visible_grid,
        .channels      = { cmfs.x_bar, cmfs.y_bar, cmfs.z_bar },
        .cie_xyz       = true,
        .display_scale = luminous_efficacy_lm_w,
    };
}

auto band_sensor( Band const& band, ColorMatchingFunctions const& cmfs ) -> Sensor
{
    if ( band.id == BandId::Visible )
    {
        return visible_sensor( cmfs );
    }

    auto sensor = Sensor{ .grid = band_grid( band ) };

    // Red (channel 0) gets the longest wavelengths, blue (channel 2) the shortest. The
    // outer channels stay at 1 out to the band's ends.
    auto const responses = std::array{
        ChannelResponse{ 2.0F / 3.0F, 2.0F },
        ChannelResponse{ 1.0F / 3.0F, 2.0F / 3.0F },
        ChannelResponse{ -1.0F, 1.0F / 3.0F },
    };
    for ( auto channel = 0UZ; channel < responses.size( ); ++channel )
    {
        auto& spectrum = sensor.channels[ channel ];
        for ( auto index = 0U; index < sensor.grid.count; ++index )
        {
            auto const position = static_cast< float32 >( index )
                                / static_cast< float32 >( sensor.grid.count - 1U );
            spectrum.wavelengths_nm.push_back( sensor.grid.wavelength_nm( index ) );
            spectrum.values.push_back( responses[ channel ]( position ) );
        }
    }
    return sensor;
}

} // namespace ltb::ems
