// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/sources.hpp"

// external
#include <gtest/gtest.h>

// standard
#include <algorithm>

namespace ltb::ems
{
namespace
{

TEST( SourcesTest, XRayTubeSpectrumHasUnitIntegralBelowItsPeakVoltage )
{
    auto const no_filter = Spectrum{ .wavelengths_nm = { 0.001F, 1.0F }, .values = { 0.0F, 0.0F } };
    auto const spectrum  = xray_tube_spectrum( 80.0F, no_filter, 0.0F );
    EXPECT_NEAR( integral( spectrum ), 1.0, 1e-3 );
    // Nothing above 80 keV (below 1.239842 / 80 nm).
    EXPECT_EQ( evaluate( spectrum, 1.239842F / 85.0F ), 0.0F );
    EXPECT_GT( evaluate( spectrum, 1.239842F / 40.0F ), 0.0F );
}

TEST( SourcesTest, FiltrationHardensTheBeam )
{
    // An absorber that removes everything below 30 keV (above 0.0413 nm).
    auto const filter = Spectrum{
        .wavelengths_nm = { 0.001F, 0.041F, 0.042F, 1.0F },
        .values         = { 0.0F, 0.0F, 1e6F, 1e6F },
    };
    auto const spectrum = xray_tube_spectrum( 80.0F, filter, 0.01F );
    EXPECT_NEAR( integral( spectrum ), 1.0, 1e-3 );
    EXPECT_EQ( evaluate( spectrum, 1.239842F / 20.0F ), 0.0F );
}

TEST( SourcesTest, LineSpectrumIsANarrowUnitPeak )
{
    auto const spectrum = line_spectrum( 2.45e9, 1e7 );
    EXPECT_NEAR( integral( spectrum ), 1.0, 1e-3 );
    auto const center_nm = static_cast< float32 >( 299792458.0 / 2.45e9 * 1e9 );
    auto const peak      = std::ranges::max( spectrum.values );
    EXPECT_NEAR( evaluate( spectrum, center_nm ), peak, peak * 0.01F );
    // Half the peak at half the bandwidth away (5 MHz is 0.2% of 2.45 GHz).
    EXPECT_NEAR(
        evaluate( spectrum, center_nm * ( 1.0F + 5e6F / 2.45e9F ) ),
        0.5F * peak,
        0.03F * peak
    );
}

} // namespace
} // namespace ltb::ems
