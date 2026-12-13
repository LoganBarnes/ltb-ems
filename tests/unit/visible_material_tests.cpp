// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/visible_material.hpp"

// external
#include <gtest/gtest.h>

namespace ltb::ems
{
namespace
{

class VisibleMaterialTest : public ::testing::Test
{
protected:
    static auto SetUpTestSuite( ) -> void
    {
        auto loaded = load_material_library( );
        ASSERT_TRUE( loaded ) << loaded.error( ).debug_error_message( );
        library_ = std::move( *loaded );
    }

    static auto convert( std::string_view const id, float32 const roughness = 0.0F ) -> Material
    {
        auto const data = find_material( library_, id );
        EXPECT_TRUE( data ) << data.error( ).debug_error_message( );
        auto material = visible_material( *data, roughness );
        EXPECT_TRUE( material ) << material.error( ).debug_error_message( );
        return material ? *material : Material{ };
    }

    static std::vector< MaterialData > library_;
};

std::vector< MaterialData > VisibleMaterialTest::library_ = { };

TEST_F( VisibleMaterialTest, DiffuseMaterialsUseTheirMeasuredReflectance )
{
    auto const drywall = convert( "drywall" );
    EXPECT_EQ( drywall.surface, Surface::Diffuse );
    EXPECT_NEAR( evaluate( drywall.albedo, 550.0F ), 0.85F, 0.1F );
}

TEST_F( VisibleMaterialTest, MetalsAreConductors )
{
    auto const aluminum = convert( "aluminum", 0.2F );
    EXPECT_EQ( aluminum.surface, Surface::Conductor );
    EXPECT_NEAR( evaluate( aluminum.ior_k, 550.0F ), 6.6F, 0.3F );
    EXPECT_FLOAT_EQ( aluminum.roughness, 0.2F );
}

TEST_F( VisibleMaterialTest, ClearMaterialsAreDielectricsThatAbsorbALittle )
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

TEST_F( VisibleMaterialTest, MaterialsNeverSeenInVisibleLightAreGrey )
{
    auto const bone = convert( "bone" );
    EXPECT_EQ( bone.surface, Surface::Diffuse );
    EXPECT_FLOAT_EQ( evaluate( bone.albedo, 550.0F ), 0.5F );
}

TEST_F( VisibleMaterialTest, MaterialsWithoutVisibleDataAreAnError )
{
    auto const empty = MaterialData{ .id = "empty" };
    EXPECT_FALSE( visible_material( empty, 0.0F ) );
}

} // namespace
} // namespace ltb::ems
