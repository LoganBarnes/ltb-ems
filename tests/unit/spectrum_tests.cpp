// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/spectrum.hpp"

// external
#include <gtest/gtest.h>

namespace ltb::ems
{
namespace
{

auto ramp( ) -> Spectrum
{
    return { .wavelengths_nm = { 400.0F, 500.0F, 700.0F }, .values = { 1.0F, 3.0F, 2.0F } };
}

TEST( SpectrumTest, InterpolatesLinearlyBetweenWavelengths )
{
    auto const spectrum = ramp( );

    EXPECT_FLOAT_EQ( evaluate( spectrum, 400.0F ), 1.0F );
    EXPECT_FLOAT_EQ( evaluate( spectrum, 450.0F ), 2.0F );
    EXPECT_FLOAT_EQ( evaluate( spectrum, 500.0F ), 3.0F );
    EXPECT_FLOAT_EQ( evaluate( spectrum, 650.0F ), 2.25F );
}

TEST( SpectrumTest, KeepsItsEndValuesOutsideTheTable )
{
    EXPECT_FLOAT_EQ( evaluate( ramp( ), 300.0F ), 1.0F );
    EXPECT_FLOAT_EQ( evaluate( ramp( ), 900.0F ), 2.0F );
    EXPECT_FLOAT_EQ( evaluate( constant_spectrum( 0.7F ), 555.0F ), 0.7F );
}

TEST( SpectrumTest, ScalesEveryValue )
{
    auto const doubled = scaled( ramp( ), 2.0F );
    EXPECT_EQ( doubled.wavelengths_nm, ramp( ).wavelengths_nm );
    EXPECT_EQ( doubled.values, ( std::vector{ 2.0F, 6.0F, 4.0F } ) );
}

TEST( SpectrumTest, ValidationNamesTheProblem )
{
    auto const error = []( Spectrum const& spectrum ) {
        auto const result = validate_spectrum( spectrum, "test" );
        return result ? std::string{ } : result.error( ).error_message( );
    };

    EXPECT_EQ( error( ramp( ) ), "" );
    EXPECT_NE( error( Spectrum{ } ).find( "'test' has no values" ), std::string::npos );
    EXPECT_NE(
        error( { .wavelengths_nm = { 400.0F }, .values = { 1.0F, 2.0F } } )
            .find( "2 values for 1" ),
        std::string::npos
    );
    EXPECT_NE(
        error( { .wavelengths_nm = { 400.0F, 400.0F }, .values = { 1.0F, 2.0F } } )
            .find( "400 nm followed by 400 nm" ),
        std::string::npos
    );
}

TEST( SpectrumTest, SamplesOnAGrid )
{
    auto const grid    = SpectralGrid{ .first_nm = 400.0F, .step_nm = 50.0F, .count = 5U };
    auto const samples = sample( ramp( ), grid );

    EXPECT_EQ( samples, ( std::vector{ 1.0F, 2.0F, 3.0F, 2.75F, 2.5F } ) );
    EXPECT_EQ( grid.last_nm( ), 600.0F );
}

TEST( SpectrumTest, VisibleGridCoversTheVisibleRangeEveryNanometer )
{
    EXPECT_EQ( visible_grid.first_nm, 380.0F );
    EXPECT_EQ( visible_grid.last_nm( ), 780.0F );
    EXPECT_EQ( visible_grid.step_nm, 1.0F );
}

TEST( SpectrumTest, IntegratesProductsWithTheTrapezoidRule )
{
    auto const grid = SpectralGrid{ .first_nm = 400.0F, .step_nm = 1.0F, .count = 301U };

    // A constant 2 times a constant 3 over 300 nm.
    EXPECT_FLOAT_EQ(
        integrate_product( constant_spectrum( 2.0F ), constant_spectrum( 3.0F ), grid ),
        1800.0F
    );

    // A linear ramp is integrated exactly: 1 to 3 over 400-500 nm, then 3 to 2 over 500-700.
    EXPECT_FLOAT_EQ(
        integrate_product( ramp( ), constant_spectrum( 1.0F ), grid ),
        200.0F + 500.0F
    );
}

TEST( SpectrumTest, LogarithmicGridsHaveAConstantRatio )
{
    auto const grid = log_grid( 10.0F, 1000.0F, 401U );
    EXPECT_TRUE( grid.logarithmic( ) );
    EXPECT_FLOAT_EQ( grid.wavelength_nm( 0U ), 10.0F );
    EXPECT_NEAR( grid.wavelength_nm( 200U ), 100.0F, 1e-3F );
    EXPECT_NEAR( grid.last_nm( ), 1000.0F, 1e-2F );

    auto const linear = linear_grid( 8000.0F, 14000.0F, 401U );
    EXPECT_FALSE( linear.logarithmic( ) );
    EXPECT_FLOAT_EQ( linear.step_nm, 15.0F );
}

TEST( SpectrumTest, ZeroOutsideEndsAtZero )
{
    auto const spectrum = zero_outside(
        Spectrum{ .wavelengths_nm = { 500.0F, 600.0F }, .values = { 1.0F, 2.0F } }
    );
    EXPECT_EQ( evaluate( spectrum, 400.0F ), 0.0F );
    EXPECT_EQ( evaluate( spectrum, 700.0F ), 0.0F );
    EXPECT_FLOAT_EQ( evaluate( spectrum, 550.0F ), 1.5F );
}

} // namespace
} // namespace ltb::ems
