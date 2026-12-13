// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/scene_description.hpp"

// project
#include "ltb/ems/lighting.hpp"
#include "ltb/ems/sources.hpp"

// external
#include <gtest/gtest.h>

// standard
#include <cmath>
#include <numbers>

namespace ltb::ems
{
namespace
{

/// \brief A 1 m square facing +Z.
auto square( ) -> TriangleMesh
{
    return TriangleMesh{
        .positions
        = { { 0.0F, 0.0F, 0.0F },
            { 1.0F, 0.0F, 0.0F },
            { 1.0F, 1.0F, 0.0F },
            { 0.0F, 1.0F, 0.0F } },
        .indices = { 0U, 1U, 2U, 0U, 2U, 3U },
    };
}

auto one_material( MaterialDescription material ) -> SceneDescription
{
    return SceneDescription{
        .meshes    = { square( ) },
        .instances = { { .mesh = 0U, .material = 0U } },
        .materials = { std::move( material ) },
    };
}

class SceneDescriptionTest : public ::testing::Test
{
protected:
    static auto SetUpTestSuite( ) -> void
    {
        auto spectra = load_standard_spectra( );
        ASSERT_TRUE( spectra ) << spectra.error( ).debug_error_message( );
        spectra_     = std::move( *spectra );
        auto library = load_material_library( );
        ASSERT_TRUE( library ) << library.error( ).debug_error_message( );
        library_ = std::move( *library );
    }

    static auto in_band( SceneDescription const& description, BandId const id ) -> Scene
    {
        auto scene = band_scene( description, band( id ), spectra_, library_ );
        EXPECT_TRUE( scene ) << scene.error( ).debug_error_message( );
        return scene ? std::move( *scene ) : Scene{ };
    }

    static StandardSpectra             spectra_;
    static std::vector< MaterialData > library_;
};

StandardSpectra             SceneDescriptionTest::spectra_ = { };
std::vector< MaterialData > SceneDescriptionTest::library_ = { };

TEST_F( SceneDescriptionTest, MaterialsKeepTheirTemperature )
{
    auto const scene = in_band(
        one_material( { .name = "skin", .library_id = "skin", .temperature_k = 307.0F } ),
        BandId::ThermalInfrared
    );
    EXPECT_EQ( scene.materials.front( ).temperature_k, 307.0F );
}

TEST_F( SceneDescriptionTest, MicrowaveDoorMeshBlocksMicrowavesButNotLight )
{
    auto const door = one_material( {
        .name       = "door",
        .library_id = "steel",
        .mesh = MetalMesh{ .opening_m = 0.002F, .open_fraction = 0.7F, .thickness_m = 0.001F },
    } );
    // 12 cm microwaves see solid steel.
    EXPECT_EQ( in_band( door, BandId::Microwave ).materials.front( ).surface, Surface::Conductor );
    // Light passes 70% through the holes.
    auto const visible = in_band( door, BandId::Visible ).materials.front( );
    EXPECT_EQ( visible.surface, Surface::Dielectric );
    EXPECT_FLOAT_EQ( evaluate( visible.ior_n, 550.0F ), 1.0F );
    EXPECT_NEAR( std::exp( -evaluate( visible.absorption_per_m, 550.0F ) * 0.001F ), 0.7F, 1e-4F );
}

TEST_F( SceneDescriptionTest, PoweredEmittersRadiateTheirPowerFromTheirSurface )
{
    auto const antenna   = one_material( {
          .name    = "magnetron",
          .emitter = EmitterDescription{
              .spectrum      = "magnetron",
              .power_w       = 800.0F,
              .frequency_mhz = 2450.0F,
              .bandwidth_mhz = 10.0F
        },
    } );
    auto const microwave = in_band( antenna, BandId::Microwave ).materials.front( );
    // A Lambertian surface of 1 m^2 radiating 800 W has radiance 800 / pi W m^-2 sr^-1.
    EXPECT_NEAR(
        integral( microwave.emission_w_m2_sr_nm ),
        800.0 / std::numbers::pi,
        800.0 / std::numbers::pi * 0.01
    );
    // and nothing in other bands.
    auto const visible = in_band( antenna, BandId::Visible ).materials.front( );
    EXPECT_FLOAT_EQ( evaluate( visible.emission_w_m2_sr_nm, 550.0F ), 0.0F );
}

TEST_F( SceneDescriptionTest, LampsOnlyShineInVisibleLight )
{
    auto const lamp    = one_material( {
           .name    = "lamp",
           .emitter = EmitterDescription{ .spectrum = "fl11", .luminance_cd_m2 = 5000.0F },
    } );
    auto const visible = in_band( lamp, BandId::Visible ).materials.front( );
    EXPECT_NEAR( luminance_cd_m2( visible.emission_w_m2_sr_nm, spectra_.cie_1931 ), 5000.0F, 5.0F );
    auto const xray = in_band( lamp, BandId::XRay ).materials.front( );
    EXPECT_FLOAT_EQ( evaluate( xray.emission_w_m2_sr_nm, 0.02F ), 0.0F );
}

TEST_F( SceneDescriptionTest, TheSunIsOnlyThereIfTheSceneHasOne )
{
    auto description = one_material( { .name = "wall", .library_id = "drywall" } );
    EXPECT_FALSE( in_band( description, BandId::Visible ).lighting.sun );
    description.direction_to_sun = glm::vec3{ 0.0F, 0.0F, 1.0F };
    EXPECT_TRUE( in_band( description, BandId::Visible ).lighting.sun );
    // and the sun has no X-rays to speak of (the atmosphere stops them).
    auto const xray = in_band( description, BandId::XRay ).lighting;
    ASSERT_TRUE( xray.sun );
    EXPECT_FLOAT_EQ( evaluate( xray.sun->irradiance_w_m2_nm, 0.02F ), 0.0F );
}

TEST_F( SceneDescriptionTest, UnknownLibraryMaterialsAreErrors )
{
    auto const description = one_material( { .name = "wall", .library_id = "unobtainium" } );
    EXPECT_FALSE( band_scene( description, band( BandId::Visible ), spectra_, library_ ) );
}

} // namespace
} // namespace ltb::ems
