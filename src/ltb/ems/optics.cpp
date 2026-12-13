// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/optics.hpp"

// standard
#include <algorithm>
#include <cmath>
#include <complex>
#include <ranges>

namespace ltb::ems
{
namespace
{

struct SellmeierAt
{
    SellmeierCoefficients const& coefficients;

    auto operator( )( float32 const wavelength_nm ) const -> float32
    {
        return sellmeier_ior( coefficients, wavelength_nm );
    }
};

} // namespace

auto sellmeier_ior( SellmeierCoefficients const& coefficients, float32 const wavelength_nm )
    -> float32
{
    auto const lambda2 = ( wavelength_nm * 1e-3F ) * ( wavelength_nm * 1e-3F );
    auto const terms = ( coefficients.b * lambda2 ) / ( glm::vec3( lambda2 ) - coefficients.c_um2 );
    return std::sqrt( 1.0F + terms.x + terms.y + terms.z );
}

auto sellmeier_ior( SellmeierCoefficients const& coefficients ) -> Spectrum
{
    auto wavelengths = std::vector< float32 >( visible_grid.count );
    for ( auto index = 0U; index < visible_grid.count; ++index )
    {
        wavelengths[ index ]
            = visible_grid.first_nm + ( static_cast< float32 >( index ) * visible_grid.step_nm );
    }
    auto values = wavelengths | std::views::transform( SellmeierAt{ coefficients } )
                | std::ranges::to< std::vector >( );
    return { .wavelengths_nm = std::move( wavelengths ), .values = std::move( values ) };
}

auto fresnel_dielectric(
    float32 const cos_incident,
    float32 const eta_outside,
    float32 const eta_inside
) -> float32
{
    auto const cos_i  = std::clamp( cos_incident, 0.0F, 1.0F );
    auto const eta    = eta_outside / eta_inside;
    auto const sin2_t = eta * eta * ( 1.0F - ( cos_i * cos_i ) );
    if ( sin2_t >= 1.0F )
    {
        return 1.0F; // Total internal reflection.
    }
    auto const cos_t    = std::sqrt( 1.0F - sin2_t );
    auto const parallel = ( ( eta_inside * cos_i ) - ( eta_outside * cos_t ) )
                        / ( ( eta_inside * cos_i ) + ( eta_outside * cos_t ) );
    auto const perpendicular = ( ( eta_outside * cos_i ) - ( eta_inside * cos_t ) )
                             / ( ( eta_outside * cos_i ) + ( eta_inside * cos_t ) );
    return 0.5F * ( ( parallel * parallel ) + ( perpendicular * perpendicular ) );
}

auto fresnel_conductor( float32 const cos_incident, float32 const n, float32 const k ) -> float32
{
    // The Fresnel equations with a complex index (Born and Wolf, Principles of Optics).
    using Complex     = std::complex< float32 >;
    auto const cos_i  = std::clamp( cos_incident, 0.0F, 1.0F );
    auto const eta    = Complex{ n, k };
    auto const sin2_i = 1.0F - ( cos_i * cos_i );
    auto const cos_t  = std::sqrt( Complex{ 1.0F } - ( Complex{ sin2_i } / ( eta * eta ) ) );
    auto const r_s
        = ( Complex{ cos_i } - ( eta * cos_t ) ) / ( Complex{ cos_i } + ( eta * cos_t ) );
    auto const r_p = ( ( eta * cos_i ) - cos_t ) / ( ( eta * cos_i ) + cos_t );
    return 0.5F * ( std::norm( r_s ) + std::norm( r_p ) );
}

auto airy_encircled_energy( float64 const x ) -> float64
{
    auto const j0 = std::cyl_bessel_j( 0.0, x );
    auto const j1 = std::cyl_bessel_j( 1.0, x );
    return 1.0 - ( j0 * j0 ) - ( j1 * j1 );
}

auto airy_radius_table( ) -> std::vector< float32 >
{
    constexpr auto entries = 401U;
    constexpr auto max_x   = 1000.0;

    auto table = std::vector< float32 >( entries );
    for ( auto index = 0U; index < entries; ++index )
    {
        auto const energy
            = static_cast< float64 >( airy_table_max_energy ) * index / ( entries - 1U );

        // The encircled energy never decreases, so bisection finds where it first reaches
        // `energy`.
        auto low  = 0.0;
        auto high = max_x;
        for ( auto step = 0; step < 60; ++step )
        {
            auto const middle                                         = 0.5 * ( low + high );
            ( airy_encircled_energy( middle ) < energy ? low : high ) = middle;
        }
        table[ index ] = static_cast< float32 >( high );
    }
    table.front( ) = 0.0F;
    return table;
}

} // namespace ltb::ems
