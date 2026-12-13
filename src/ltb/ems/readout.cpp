// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/readout.hpp"

// standard
#include <algorithm>
#include <cmath>

namespace ltb::ems
{
namespace
{

/// \brief The value at `fraction` (0 to 1) of the way through `values` sorted (which
///        reorders them). `values` must not be empty.
auto percentile_of( std::vector< float32 >& values, float32 const fraction ) -> float32
{
    auto const rank = static_cast< size_t >(
        std::clamp( fraction, 0.0F, 1.0F ) * static_cast< float32 >( values.size( ) - 1UZ )
    );
    std::ranges::nth_element( values, values.begin( ) + static_cast< std::ptrdiff_t >( rank ) );
    return values[ rank ];
}

} // namespace

auto auto_exposure_ev100(
    std::vector< glm::vec3 > const& channels,
    bool const                      cie_xyz,
    float32 const                   percentile
) -> std::optional< float32 >
{
    auto brightness = std::vector< float32 >{ };
    brightness.reserve( channels.size( ) );
    for ( auto const& pixel : channels )
    {
        auto const value = cie_xyz ? pixel.y : std::max( { pixel.x, pixel.y, pixel.z } );
        if ( ( value > 0.0F ) && std::isfinite( value ) )
        {
            brightness.push_back( value );
        }
    }
    if ( brightness.empty( ) )
    {
        return std::nullopt;
    }
    // White is 1.2 * 2^EV100 (ISO 12232 saturation, as `exposure_scale`).
    return std::log2( percentile_of( brightness, percentile ) / 1.2F );
}

auto auto_display_range(
    std::vector< glm::vec3 > const& channels,
    float32 const                   black_percentile,
    float32 const                   min_span
) -> std::optional< DisplayRange >
{
    if ( channels.empty( ) )
    {
        return std::nullopt;
    }
    auto black  = glm::vec3{ 0.0F };
    auto values = std::vector< float32 >( channels.size( ) );
    for ( auto channel = 0; channel < 3; ++channel )
    {
        for ( auto index = 0UZ; index < channels.size( ); ++index )
        {
            values[ index ] = channels[ index ][ channel ];
        }
        auto const value = percentile_of( values, black_percentile );
        black[ channel ] = std::isfinite( value ) ? std::max( value, 0.0F ) : 0.0F;
    }

    auto above_black = std::vector< glm::vec3 >{ };
    above_black.reserve( channels.size( ) );
    for ( auto const& pixel : channels )
    {
        above_black.push_back( glm::max( pixel - black, glm::vec3{ 0.0F } ) );
    }
    auto const exposure  = auto_exposure_ev100( above_black, false );
    auto const min_white = min_span * std::max( { black.x, black.y, black.z } );
    if ( !exposure && !( min_white > 0.0F ) )
    {
        return std::nullopt;
    }
    // White is 1.2 * 2^EV100.
    auto const min_exposure = min_white > 0.0F ? std::log2( min_white / 1.2F ) : *exposure;
    return DisplayRange{
        .exposure_ev100 = std::max( exposure.value_or( min_exposure ), min_exposure ),
        .black_level    = black,
    };
}

auto find_source(
    std::vector< glm::vec3 > const& channels,
    glm::uvec2 const                size,
    float32 const                   max_area
) -> std::optional< glm::vec2 >
{
    if ( channels.empty( ) || ( channels.size( ) != static_cast< size_t >( size.x ) * size.y ) )
    {
        return std::nullopt;
    }
    auto brightness = std::vector< float32 >{ };
    brightness.reserve( channels.size( ) );
    for ( auto const& pixel : channels )
    {
        auto const value = std::max( { pixel.x, pixel.y, pixel.z } );
        brightness.push_back( std::isfinite( value ) ? value : 0.0F );
    }
    auto       sorted    = brightness;
    auto const brightest = percentile_of( sorted, 0.999F );
    if ( !( brightest > 0.0F ) )
    {
        return std::nullopt;
    }

    auto const threshold = 0.5F * brightest;
    auto       sum       = glm::dvec2{ 0.0 };
    auto       weight    = 0.0;
    auto       count     = 0UZ;
    for ( auto index = 0UZ; index < brightness.size( ); ++index )
    {
        if ( brightness[ index ] > threshold )
        {
            auto const w
                = static_cast< float64 >( std::min( brightness[ index ], brightest ) - threshold );
            auto const x = static_cast< float64 >( index % size.x ) + 0.5;
            auto const y = static_cast< float64 >( index / size.x ) + 0.5;
            sum += w * glm::dvec2{ x, y };
            weight += w;
            ++count;
        }
    }
    if ( ( weight <= 0.0 )
         || ( static_cast< float32 >( count )
              > max_area * static_cast< float32 >( brightness.size( ) ) ) )
    {
        return std::nullopt;
    }
    return glm::vec2( sum / weight );
}

auto received_power_w( std::vector< glm::vec3 > const& channels, Band const& band ) -> float32
{
    if ( channels.empty( ) )
    {
        return 0.0F;
    }
    auto sum = 0.0;
    for ( auto const& pixel : channels )
    {
        sum += static_cast< float64 >( pixel.x + pixel.y + pixel.z );
    }
    auto const radiance     = sum / static_cast< float64 >( channels.size( ) );
    auto const wavelength_m = static_cast< float64 >( center_wavelength_nm( band ) ) * 1e-9;
    return static_cast< float32 >( 0.5 * wavelength_m * wavelength_m * radiance );
}

auto to_dbm( float32 const power_w ) -> float32
{
    return 10.0F * std::log10( power_w / 1e-3F );
}

} // namespace ltb::ems
