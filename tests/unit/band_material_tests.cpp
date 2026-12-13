// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/band_material.hpp"

// external
#include <gtest/gtest.h>

namespace ltb::ems
{
namespace
{

class BandMaterialTest : public ::testing::Test
{
protected:
    static auto SetUpTestSuite( ) -> void
    {
        auto loaded = load_material_library( );
        ASSERT_TRUE( loaded ) << loaded.error( ).debug_error_message( );
        library_ = std::move( *loaded );
    }

    static auto convert(
        std::string_view const id,
        float32 const          roughness = 0.0F,
        BandId const           band_id   = BandId::Visible
    ) -> Material
    {
        auto const data = find_material( library_, id );
        EXPECT_TRUE( data ) << data.error( ).debug_error_message( );
        auto material = band_material( *data, band( band_id ), roughness );
        EXPECT_TRUE( material ) << material.error( ).debug_error_message( );
        return material ? *material : Material{ };
    }

    static std::vector< MaterialData > library_;
};

std::vector< MaterialData > BandMaterialTest::library_ = { };

TEST_F( BandMaterialTest, DiffuseMaterialsUseTheirMeasuredReflectance )
{
    auto const drywall = convert( "drywall" );
    EXPECT_EQ( drywall.surface, Surface::Diffuse );
    EXPECT_NEAR( evaluate( drywall.albedo, 550.0F ), 0.85F, 0.1F );
}

TEST_F( BandMaterialTest, MetalsAreConductors )
{
    auto const aluminum = convert( "aluminum", 0.2F );
    EXPECT_EQ( aluminum.surface, Surface::Conductor );
    EXPECT_NEAR( evaluate( aluminum.ior_k, 550.0F ), 6.6F, 0.3F );
    EXPECT_FLOAT_EQ( aluminum.roughness, 0.2F );
}

TEST_F( BandMaterialTest, ClearMaterialsAreDielectricsThatAbsorbALittle )
{
    auto const glass = convert( "window_glass" );
    EXPECT_EQ( glass.surface, Surface::Dielectric );
    EXPECT_NEAR( evaluate( glass.ior_n, 550.0F ), 1.52F, 0.01F );

    // k = 2.2e-7 at 550 nm is 4 pi k / lambda = 5 per meter: 3% lost through a 6 mm pane.
    EXPECT_NEAR( evaluate( glass.absorption_per_m, 550.0F ), 5.0F, 0.5F );

    auto const water = convert( "water" );
    EXPECT_EQ( water.surface, Surface::Dielectric );
    EXPECT_NEAR( evaluate( water.ior_n, 589.0F ), 1.333F, 0.002F );
}

TEST_F( BandMaterialTest, MaterialsNeverSeenInVisibleLightAreGrey )
{
    auto const bone = convert( "bone" );
    EXPECT_EQ( bone.surface, Surface::Diffuse );
    EXPECT_FLOAT_EQ( evaluate( bone.albedo, 550.0F ), 0.5F );
}

TEST_F( BandMaterialTest, MaterialsWithoutVisibleDataAreAnError )
{
    auto const empty = MaterialData{ .id = "empty" };
    EXPECT_FALSE( band_material( empty, band( BandId::Visible ), 0.0F ) );
}

TEST_F( BandMaterialTest, GlassIsOpaqueInThermalInfrared )
{
    // Silica's Reststrahlen band: k ~ 1 near 9 um absorbs within micrometers.
    auto const glass = convert( "window_glass", 0.0F, BandId::ThermalInfrared );
    EXPECT_EQ( glass.surface, Surface::Conductor );
}

TEST_F( BandMaterialTest, WallsAreTranslucentToRadioAndMicrowaves )
{
    for ( auto const id : { BandId::Microwave, BandId::Radio } )
    {
        auto const drywall = convert( "drywall", 0.0F, id );
        EXPECT_EQ( drywall.surface, Surface::Dielectric ) << band( id ).name;
        // Gypsum loses a few dB over a 13 mm board, not everything.
        auto const absorption
            = evaluate( drywall.absorption_per_m, center_wavelength_nm( band( id ) ) );
        EXPECT_LT( absorption * 0.0127F, 1.0F ) << band( id ).name;
    }
}

TEST_F( BandMaterialTest, LeadStopsXRaysButSoftTissueDoesNot )
{
    auto const lead = convert( "lead", 0.0F, BandId::XRay );
    EXPECT_EQ( lead.surface, Surface::Conductor );

    auto const muscle = convert( "muscle", 0.0F, BandId::XRay );
    EXPECT_EQ( muscle.surface, Surface::Dielectric );

    // n = 1 - 1e-7: no contrast, so even drywall (rough in visible light) is smooth.
    EXPECT_EQ( convert( "drywall", 0.5F, BandId::XRay ).roughness, 0.0F );
    // Muscle's attenuation at 60 keV is ~0.2 cm^2/g times 1.05 g/cm^3 (NIST XCOM).
    EXPECT_NEAR( evaluate( muscle.absorption_per_m, 1.239842F / 60.0F ), 21.0F, 6.0F );
}

TEST_F( BandMaterialTest, SurfacesGetSmootherAtLongerWavelengths )
{
    EXPECT_FLOAT_EQ( band_roughness( 0.6F, band( BandId::Visible ) ), 0.6F );
    EXPECT_FLOAT_EQ( band_roughness( 0.6F, band( BandId::Microwave ) ), 0.0F );
    // Thermal infrared (10 um) is still shorter than the bumps assumed to make surfaces
    // rough (20 um to 1 mm).
    EXPECT_FLOAT_EQ( band_roughness( 0.6F, band( BandId::ThermalInfrared ) ), 0.6F );
    EXPECT_FLOAT_EQ( band_roughness( 0.6F, band( BandId::Radio ) ), 0.0F );
}

} // namespace
} // namespace ltb::ems
