// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/readout.hpp"

// external
#include <gtest/gtest.h>

// standard
#include <cmath>
#include <utility>

namespace ltb::ems
{
namespace
{

TEST( ReadoutTest, AutoExposureMakesTheBrightPixelsWhite )
{
    auto channels = std::vector< glm::vec3 >( 100U, glm::vec3{ 0.0F, 1.2F, 0.0F } );
    channels[ 0 ] = { 0.0F, 1.2e6F, 0.0F }; // A single hot pixel is ignored.
    auto const ev = auto_exposure_ev100( channels, true );
    ASSERT_TRUE( ev );
    EXPECT_NEAR( *ev, 0.0F, 1e-5F );

    EXPECT_FALSE( auto_exposure_ev100( std::vector< glm::vec3 >( 10U ), false ) );
    EXPECT_FALSE( auto_exposure_ev100( { }, false ) );
}

TEST( ReadoutTest, AutoExposureFindsASmallSourceInTheDark )
{
    // 2 bright pixels among 1000 black ones (an X-ray tube seen through a wall).
    auto channels  = std::vector< glm::vec3 >( 1000U, glm::vec3{ 0.0F } );
    channels[ 10 ] = glm::vec3{ 2.4F };
    channels[ 11 ] = glm::vec3{ 2.4F };
    auto const ev  = auto_exposure_ev100( channels, false );
    ASSERT_TRUE( ev );
    EXPECT_NEAR( *ev, 1.0F, 1e-5F );
}

TEST( ReadoutTest, DisplayRangeSpansTheImage )
{
    // A room at 10, 20, 30 (per channel) with a warmer object 4.8 above it.
    auto channels = std::vector< glm::vec3 >( 200U, glm::vec3{ 10.0F, 20.0F, 30.0F } );
    for ( auto index = 100UZ; index < 200UZ; ++index )
    {
        channels[ index ] += glm::vec3{ 4.8F };
    }
    auto const range = auto_display_range( channels );
    ASSERT_TRUE( range );
    EXPECT_EQ( range->black_level, ( glm::vec3{ 10.0F, 20.0F, 30.0F } ) );
    EXPECT_NEAR( range->exposure_ev100, 2.0F, 1e-5F ); // White is 1.2 * 2^2.

    // A uniform image shows the minimum span: 10% of 24 above black is white.
    auto const uniform = auto_display_range( std::vector< glm::vec3 >( 10U, glm::vec3{ 24.0F } ) );
    ASSERT_TRUE( uniform );
    EXPECT_NEAR( uniform->exposure_ev100, 1.0F, 1e-5F );
    EXPECT_FALSE( auto_display_range( std::vector< glm::vec3 >( 10U, glm::vec3{ 0.0F } ) ) );
}

TEST( ReadoutTest, FindsTheCentroidOfABrightSource )
{
    // A dim 10x10 image with a bright 2x2 spot whose top-left pixel is (6, 3).
    auto const size     = glm::uvec2{ 10U, 10U };
    auto       channels = std::vector< glm::vec3 >( 100U, glm::vec3{ 0.1F } );
    for ( auto const& [ x, y ] : { std::pair{ 6U, 3U }, { 7U, 3U }, { 6U, 4U }, { 7U, 4U } } )
    {
        channels[ ( y * size.x ) + x ] = glm::vec3{ 0.0F, 5.0F, 0.0F };
    }
    auto const source = find_source( channels, size );
    ASSERT_TRUE( source );
    EXPECT_NEAR( source->x, 7.0F, 1e-5F );
    EXPECT_NEAR( source->y, 4.0F, 1e-5F );

    // Nothing stands out in a uniform image, or a black one.
    EXPECT_FALSE( find_source( std::vector< glm::vec3 >( 100U, glm::vec3{ 1.0F } ), size ) );
    EXPECT_FALSE( find_source( std::vector< glm::vec3 >( 100U ), size ) );
}

TEST( ReadoutTest, ReceivedPowerFollowsTheAntennaTheorem )
{
    // 1e-12 W m^-2 sr^-1 everywhere at 3 m: 0.5 * 9 * 1e-12 W.
    auto const& radio  = band( BandId::Radio );
    auto const  lambda = static_cast< float64 >( center_wavelength_nm( radio ) ) * 1e-9;
    auto const  power  = received_power_w(
        std::vector< glm::vec3 >( 4U, glm::vec3{ 1e-12F, 0.0F, 0.0F } ),
        radio
    );
    EXPECT_NEAR( power, 0.5 * lambda * lambda * 1e-12, 1e-15 );
    EXPECT_NEAR( to_dbm( 1e-3F ), 0.0F, 1e-5F );
    EXPECT_NEAR( to_dbm( 1e-13F ), -100.0F, 1e-3F );
}

} // namespace
} // namespace ltb::ems
