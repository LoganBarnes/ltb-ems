// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/lighting.hpp"

// external
#include <glm/gtc/constants.hpp>
#include <gtest/gtest.h>

// standard
#include <cmath>

namespace ltb::ems
{
namespace
{

class LightingTest : public ::testing::Test
{
protected:
    void SetUp( ) override
    {
        auto spectra = load_standard_spectra( );
        ASSERT_TRUE( spectra.has_value( ) ) << spectra.error( ).error_message( );
        spectra_ = std::move( spectra.value( ) );
    }

    StandardSpectra spectra_ = { };
};

TEST_F( LightingTest, LuminanceOfAnEqualEnergySpectrum )
{
    // 683 lm/W times the area under y-bar.
    auto const area
        = integrate_product( spectra_.cie_1931.y_bar, constant_spectrum( 1.0F ), visible_grid );
    EXPECT_NEAR(
        luminance_cd_m2( constant_spectrum( 1.0F ), spectra_.cie_1931 ),
        683.0F * area,
        1e-2F
    );
}

TEST_F( LightingTest, UniformSkyHasTheRequestedLuminance )
{
    auto const lighting = uniform_sky( spectra_.illuminant_d65, spectra_.cie_1931, 1234.0F );

    EXPECT_FALSE( lighting.sun.has_value( ) );
    EXPECT_NEAR(
        luminance_cd_m2( lighting.sky_radiance_w_m2_sr_nm, spectra_.cie_1931 ),
        1234.0F,
        0.1F
    );

    // Same shape as D65.
    auto const& sky = lighting.sky_radiance_w_m2_sr_nm;
    EXPECT_NEAR(
        evaluate( sky, 450.0F ) / evaluate( sky, 600.0F ),
        evaluate( spectra_.illuminant_d65, 450.0F ) / evaluate( spectra_.illuminant_d65, 600.0F ),
        1e-4F
    );
}

TEST_F( LightingTest, RadianceWithLuminanceKeepsTheSpectrumsShape )
{
    auto const& fl2      = spectra_.illuminant_fl2;
    auto const  radiance = radiance_with_luminance( fl2, spectra_.cie_1931, 10000.0F );

    EXPECT_NEAR( luminance_cd_m2( radiance, spectra_.cie_1931 ) / 10000.0F, 1.0F, 1e-5F );
    // Mercury's 546 nm line is far above the phosphor continuum at 520 nm.
    EXPECT_NEAR(
        evaluate( radiance, 546.0F ) / evaluate( radiance, 520.0F ),
        evaluate( fl2, 546.0F ) / evaluate( fl2, 520.0F ),
        1e-4F
    );
}

TEST_F( LightingTest, DaylightSunIsTheDirectSpectrum )
{
    auto const lighting = daylight( spectra_, { 0.0F, 0.0F, 1.0F } );

    ASSERT_TRUE( lighting.sun.has_value( ) );
    EXPECT_EQ( lighting.sun->direction_to_sun, ( glm::vec3{ 0.0F, 0.0F, 1.0F } ) );
    EXPECT_FLOAT_EQ( evaluate( lighting.sun->irradiance_w_m2_nm, 500.0F ), 1.3391F );
}

TEST_F( LightingTest, DaylightSkyGivesTheDiffuseIrradianceOfG173 )
{
    auto const lighting = daylight( spectra_, { 0.0F, 0.0F, 1.0F } );

    // At 500 nm: (global - direct cos 11.19 deg) / (pi (1 + cos 37 deg) / 2).
    auto const diffuse = 1.5451F - ( 1.3391F * std::cos( glm::radians( 11.19F ) ) );
    auto const expected
        = diffuse / ( glm::pi< float32 >( ) * ( 1.0F + std::cos( glm::radians( 37.0F ) ) ) * 0.5F );
    EXPECT_NEAR( evaluate( lighting.sky_radiance_w_m2_sr_nm, 500.0F ), expected, 1e-5F );

    // A clear sky is a few thousand cd m^-2, and bluer than the sun.
    auto const sky_luminance
        = luminance_cd_m2( lighting.sky_radiance_w_m2_sr_nm, spectra_.cie_1931 );
    EXPECT_GT( sky_luminance, 2000.0F );
    EXPECT_LT( sky_luminance, 10000.0F );

    auto const& sky = lighting.sky_radiance_w_m2_sr_nm;
    auto const& sun = lighting.sun->irradiance_w_m2_nm;
    EXPECT_GT(
        evaluate( sky, 450.0F ) / evaluate( sky, 650.0F ),
        evaluate( sun, 450.0F ) / evaluate( sun, 650.0F )
    );
}

TEST_F( LightingTest, PlanckRadianceAtRoomTemperature )
{
    // B(10 um, 293.15 K) = 8.864 W m^-2 sr^-1 um^-1 (2hc^2 / lambda^5 / (e^x - 1) with the
    // 2019 SI constants, computed independently).
    EXPECT_NEAR( planck_radiance_w_m2_sr_nm( 10000.0, 293.15 ), 8.864e-3, 0.001e-3 );
    // Wien's displacement law: the peak is at 2.898e6 nm K / T.
    auto const peak = 2.897771955e6 / 5772.0;
    EXPECT_GT(
        planck_radiance_w_m2_sr_nm( peak, 5772.0 ),
        planck_radiance_w_m2_sr_nm( peak * 0.95, 5772.0 )
    );
    EXPECT_GT(
        planck_radiance_w_m2_sr_nm( peak, 5772.0 ),
        planck_radiance_w_m2_sr_nm( peak * 1.05, 5772.0 )
    );
    // Rayleigh-Jeans at long wavelengths: 2 c k T / lambda^4.
    auto const lambda_m = 3.0;
    auto const rayleigh
        = 2.0 * 299792458.0 * 1.380649e-23 * 300.0 / std::pow( lambda_m, 4.0 ) * 1e-9;
    EXPECT_NEAR( planck_radiance_w_m2_sr_nm( lambda_m * 1e9, 300.0 ), rayleigh, rayleigh * 1e-3 );
    EXPECT_EQ( planck_radiance_w_m2_sr_nm( 0.01, 300.0 ), 0.0 );
}

TEST_F( LightingTest, BandDaylightOnlyHasWhatReachesTheGround )
{
    auto const up      = glm::vec3{ 0.0F, 0.0F, 1.0F };
    auto const thermal = band_daylight( spectra_, band( BandId::ThermalInfrared ), up );
    ASSERT_TRUE( thermal.sun );
    EXPECT_GT( evaluate( thermal.sun->irradiance_w_m2_nm, 10000.0F ), 0.0F );
    EXPECT_GT( evaluate( thermal.sky_radiance_w_m2_sr_nm, 10000.0F ), 0.0F );

    auto const xray = band_daylight( spectra_, band( BandId::XRay ), up );
    ASSERT_TRUE( xray.sun );
    EXPECT_EQ( evaluate( xray.sun->irradiance_w_m2_nm, 0.02F ), 0.0F );
}

} // namespace
} // namespace ltb::ems
