// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/band.hpp"

// project
#include "ltb/ems/spectral_data.hpp"

// external
#include <gtest/gtest.h>

namespace ltb::ems
{
namespace
{

TEST( BandTest, EveryBandHasAKeyAndAnIncreasingRange )
{
    for ( auto const& each : bands( ) )
    {
        EXPECT_LT( each.first_nm, each.last_nm ) << each.name;
        auto const found = find_band( each.key );
        ASSERT_TRUE( found ) << each.key;
        EXPECT_EQ( found->id, each.id );
        EXPECT_EQ( &band( each.id ), &each );
    }
    EXPECT_FALSE( find_band( "gamma" ) );
}

TEST( BandTest, GridsSpanTheBand )
{
    for ( auto const& each : bands( ) )
    {
        auto const grid = band_grid( each );
        EXPECT_EQ( grid.count, band_sample_count ) << each.name;
        EXPECT_NEAR( grid.wavelength_nm( 0U ), each.first_nm, each.first_nm * 1e-5F ) << each.name;
        EXPECT_NEAR( grid.last_nm( ), each.last_nm, each.last_nm * 1e-4F ) << each.name;
        EXPECT_EQ( grid.logarithmic( ), each.logarithmic ) << each.name;
    }
    EXPECT_EQ( band_grid( band( BandId::Visible ) ).first_nm, visible_grid.first_nm );
}

TEST( BandTest, FalseColorChannelsShareTheBand )
{
    auto const spectra = load_standard_spectra( );
    ASSERT_TRUE( spectra ) << spectra.error( ).debug_error_message( );
    auto const sensor = band_sensor( band( BandId::ThermalInfrared ), spectra->cie_1931 );
    EXPECT_FALSE( sensor.cie_xyz );
    EXPECT_EQ( sensor.display_scale, 1.0F );
    // Every wavelength is seen in full by the channels together, red at the long end.
    for ( auto const index : { 0U, 100U, 200U, 300U, 400U } )
    {
        auto const wavelength = sensor.grid.wavelength_nm( index );
        auto       total      = 0.0F;
        for ( auto const& channel : sensor.channels )
        {
            total += evaluate( channel, wavelength );
        }
        EXPECT_NEAR( total, 1.0F, 1e-4F ) << wavelength;
    }
    EXPECT_GT( evaluate( sensor.channels[ 0 ], 13900.0F ), 0.99F );
    EXPECT_GT( evaluate( sensor.channels[ 2 ], 8100.0F ), 0.99F );

    auto const visible = band_sensor( band( BandId::Visible ), spectra->cie_1931 );
    EXPECT_TRUE( visible.cie_xyz );
    EXPECT_EQ( visible.display_scale, 683.0F );
}

} // namespace
} // namespace ltb::ems
