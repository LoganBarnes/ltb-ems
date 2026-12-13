// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/spectral_data.hpp"

// external
#include <gtest/gtest.h>

// standard
#include <algorithm>

namespace ltb::ems
{
namespace
{

auto error_of( std::string_view const text ) -> std::string
{
    auto const result = parse_spectra_csv( text, "test.csv" );
    return result ? std::string{ } : result.error( ).error_message( );
}

TEST( SpectraCsvTest, ParsesNamedColumns )
{
    auto const spectra = parse_spectra_csv(
        "# A comment\n"
        "wavelength_nm, red, blue\r\n"
        "\n"
        "400,0.1,0.9\n"
        "500,0.5,0.5\n",
        "test.csv"
    );
    ASSERT_TRUE( spectra.has_value( ) ) << spectra.error( ).error_message( );
    ASSERT_EQ( spectra->size( ), 2U );

    auto const blue = find_spectrum( spectra.value( ), "blue" );
    ASSERT_TRUE( blue.has_value( ) );
    EXPECT_EQ( blue->wavelengths_nm, ( std::vector{ 400.0F, 500.0F } ) );
    EXPECT_EQ( blue->values, ( std::vector{ 0.9F, 0.5F } ) );

    EXPECT_FALSE( find_spectrum( spectra.value( ), "green" ).has_value( ) );
}

TEST( SpectraCsvTest, ReportsWhereTheTextIsWrong )
{
    EXPECT_NE( error_of( "# nothing\n" ).find( "no header" ), std::string::npos );
    EXPECT_NE( error_of( "nm,red\n" ).find( "test.csv:1: the header" ), std::string::npos );
    EXPECT_NE(
        error_of( "wavelength_nm,red\n400,1,2\n" ).find( "test.csv:2: expected 2 columns" ),
        std::string::npos
    );
    EXPECT_NE(
        error_of( "wavelength_nm,red\n400,x\n" ).find( "test.csv:2: 'x' is not a number" ),
        std::string::npos
    );
    EXPECT_NE(
        error_of( "wavelength_nm,red\n500,1\n400,1\n" ).find( "must increase" ),
        std::string::npos
    );
}

TEST( SpectraCsvTest, ReportsAMissingFile )
{
    auto const spectra = read_spectra_csv( "/does/not/exist.csv" );
    ASSERT_FALSE( spectra.has_value( ) );
    EXPECT_NE( spectra.error( ).error_message( ).find( "/does/not/exist.csv" ), std::string::npos );
}

class StandardSpectraTest : public ::testing::Test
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

TEST_F( StandardSpectraTest, YBarPeaksAt555Nanometers )
{
    auto const& y_bar = spectra_.cie_1931.y_bar;
    auto const  peak  = std::ranges::max_element( y_bar.values );
    auto const  index = static_cast< size_t >( std::distance( y_bar.values.begin( ), peak ) );

    EXPECT_FLOAT_EQ( y_bar.wavelengths_nm[ index ], 555.0F );
    EXPECT_NEAR( *peak, 1.0F, 1e-3F );

    // The area under y-bar (CIE 015:2018 gives 106.857 nm over 360-830 nm).
    EXPECT_NEAR(
        integrate_product( y_bar, constant_spectrum( 1.0F ), visible_grid ),
        106.8F,
        0.2F
    );
}

TEST_F( StandardSpectraTest, IlluminantsAreNormalizedAt560Nanometers )
{
    EXPECT_NEAR( evaluate( spectra_.illuminant_d65, 560.0F ), 100.0F, 1e-3F );
    EXPECT_NEAR( evaluate( spectra_.illuminant_a, 560.0F ), 100.0F, 1e-3F );
}

TEST_F( StandardSpectraTest, SolarSpectraMatchAstmG173 )
{
    EXPECT_FLOAT_EQ( evaluate( spectra_.solar_direct_w_m2_nm, 500.0F ), 1.3391F );
    EXPECT_FLOAT_EQ( evaluate( spectra_.solar_global_tilt_w_m2_nm, 500.0F ), 1.5451F );
    EXPECT_FLOAT_EQ( spectra_.solar_direct_w_m2_nm.wavelengths_nm.back( ), 4000.0F );
}

TEST_F( StandardSpectraTest, ColorCheckerHasEveryPatch )
{
    ASSERT_EQ( spectra_.colorchecker.size( ), 24U );
    EXPECT_EQ( spectra_.colorchecker.front( ).name, "dark_skin" );
    EXPECT_EQ( spectra_.colorchecker.back( ).name, "black_2_(1.5_d)" );

    // The white patch reflects about 90% across the visible range.
    EXPECT_NEAR( evaluate( spectra_.colorchecker[ 18 ].spectrum, 550.0F ), 0.9F, 0.03F );
}

} // namespace
} // namespace ltb::ems
