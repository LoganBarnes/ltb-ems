// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/optics.hpp"

// project
#include "ltb/ems/spectral_data.hpp"

// external
#include <gtest/gtest.h>

// standard
#include <algorithm>
#include <cmath>

namespace ltb::ems
{
namespace
{

TEST( OpticsTest, SellmeierMatchesTheGlassDataSheets )
{
    // n_d at the helium d line, 587.56 nm, from the SCHOTT data sheets.
    EXPECT_NEAR( sellmeier_ior( schott_n_bk7, 587.56F ), 1.5168F, 1e-4F );
    EXPECT_NEAR( sellmeier_ior( schott_sf11, 587.56F ), 1.78472F, 1e-4F );

    // Abbe number (n_d - 1) / (n_F - n_C), with the F (486.13 nm) and C (656.27 nm) lines:
    // 64.17 for N-BK7 and 25.68 for SF11.
    auto const abbe = []( SellmeierCoefficients const& glass ) {
        return ( sellmeier_ior( glass, 587.56F ) - 1.0F )
             / ( sellmeier_ior( glass, 486.13F ) - sellmeier_ior( glass, 656.27F ) );
    };
    EXPECT_NEAR( abbe( schott_n_bk7 ), 64.17F, 0.1F );
    EXPECT_NEAR( abbe( schott_sf11 ), 25.68F, 0.1F );
}

TEST( OpticsTest, SellmeierSpectrumCoversTheVisibleGrid )
{
    auto const ior = sellmeier_ior( schott_n_bk7 );
    ASSERT_EQ( ior.values.size( ), visible_grid.count );
    EXPECT_FLOAT_EQ( evaluate( ior, 500.0F ), sellmeier_ior( schott_n_bk7, 500.0F ) );

    // Normal dispersion: blue bends more than red.
    EXPECT_GT( ior.values.front( ), ior.values.back( ) );
}

TEST( OpticsTest, DielectricFresnelAtNormalIncidence )
{
    // ((n - 1) / (n + 1))^2: 4% for n = 1.5, from either side.
    EXPECT_NEAR( fresnel_dielectric( 1.0F, 1.0F, 1.5F ), 0.04F, 1e-6F );
    EXPECT_NEAR( fresnel_dielectric( 1.0F, 1.5F, 1.0F ), 0.04F, 1e-6F );
}

TEST( OpticsTest, DielectricFresnelVanishesAtBrewstersAngleForOnePolarization )
{
    // At Brewster's angle, atan(n), p-polarized light isn't reflected, so unpolarized
    // reflectance is half the s-polarized one: 0.5 * sin^2(theta_i - theta_t) / sin^2(theta_i +
    // theta_t).
    auto const theta_i = std::atan( 1.5F );
    auto const theta_t = std::asin( std::sin( theta_i ) / 1.5F );
    auto const r_s
        = std::pow( std::sin( theta_i - theta_t ) / std::sin( theta_i + theta_t ), 2.0F );
    EXPECT_NEAR( fresnel_dielectric( std::cos( theta_i ), 1.0F, 1.5F ), 0.5F * r_s, 1e-6F );
}

TEST( OpticsTest, DielectricFresnelReflectsEverythingPastTheCriticalAngle )
{
    // From glass (n = 1.5) to air, the critical angle is asin(1 / 1.5) = 41.8 degrees.
    EXPECT_LT( fresnel_dielectric( std::cos( 0.72F ), 1.5F, 1.0F ), 1.0F );
    EXPECT_EQ( fresnel_dielectric( std::cos( 0.74F ), 1.5F, 1.0F ), 1.0F );
    EXPECT_EQ( fresnel_dielectric( 0.0F, 1.0F, 1.5F ), 1.0F ); // Grazing.
}

TEST( OpticsTest, ConductorFresnelAtNormalIncidence )
{
    // ((n - 1)^2 + k^2) / ((n + 1)^2 + k^2).
    auto const n = 0.27F;
    auto const k = 2.78F;
    EXPECT_NEAR(
        fresnel_conductor( 1.0F, n, k ),
        ( ( ( n - 1.0F ) * ( n - 1.0F ) ) + ( k * k ) )
            / ( ( ( n + 1.0F ) * ( n + 1.0F ) ) + ( k * k ) ),
        1e-6F
    );
    // With k = 0 it is a dielectric.
    EXPECT_NEAR(
        fresnel_conductor( 0.6F, 1.5F, 0.0F ),
        fresnel_dielectric( 0.6F, 1.0F, 1.5F ),
        1e-6F
    );
    EXPECT_NEAR( fresnel_conductor( 0.0F, n, k ), 1.0F, 1e-6F );
}

TEST( OpticsTest, MeasuredMetalsReflectLikeTheirColors )
{
    auto const spectra = load_standard_spectra( );
    ASSERT_TRUE( spectra.has_value( ) ) << spectra.error( ).error_message( );

    auto const reflectance = []( ComplexIor const& metal, float32 const wavelength_nm ) {
        return fresnel_conductor(
            1.0F,
            evaluate( metal.n, wavelength_nm ),
            evaluate( metal.k, wavelength_nm )
        );
    };

    // Gold reflects red far more than blue; silver and aluminum are bright across the range.
    EXPECT_LT( reflectance( spectra->gold, 450.0F ), 0.45F );
    EXPECT_GT( reflectance( spectra->gold, 650.0F ), 0.9F );
    EXPECT_GT( reflectance( spectra->silver, 550.0F ), 0.95F );
    EXPECT_GT( reflectance( spectra->aluminum, 550.0F ), 0.9F );
}

TEST( OpticsTest, AiryPatternHas84PercentInItsCentralDisk )
{
    // The first dark ring is at x = 3.8317 (the first zero of J1), enclosing 83.8%.
    EXPECT_NEAR( airy_encircled_energy( 3.8317 ), 0.838, 0.001 );
    EXPECT_EQ( airy_encircled_energy( 0.0 ), 0.0 );

    auto const table = airy_radius_table( );
    ASSERT_EQ( table.size( ), 401U );
    EXPECT_EQ( table.front( ), 0.0F );
    EXPECT_TRUE( std::ranges::is_sorted( table ) );
    // Entry i holds the radius enclosing i / 400 * 0.99 of the power. (Compared as
    // energies: around the dark rings the energy hardly changes with the radius.)
    for ( auto const index : { 50UZ, 200UZ, 339UZ, 380UZ } )
    {
        EXPECT_NEAR(
            airy_encircled_energy( table[ index ] ),
            static_cast< float64 >( index ) / 400.0 * 0.99,
            1e-4
        ) << index;
    }
    EXPECT_NEAR( airy_encircled_energy( table.back( ) ), 0.99, 1e-4 );
}

} // namespace
} // namespace ltb::ems
