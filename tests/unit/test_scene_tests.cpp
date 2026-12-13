// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/test_scene.hpp"

// external
#include <gtest/gtest.h>

// standard
#include <algorithm>

namespace ltb::ems
{
namespace
{

constexpr auto tolerance = 1e-5F;

TEST( TestSceneTest, UnitBoxIsClosedAndFacesOutwards )
{
    auto const box = unit_box_mesh( );

    ASSERT_EQ( box.positions.size( ), 8U );
    ASSERT_EQ( box.indices.size( ), 36U );
    EXPECT_TRUE( std::ranges::all_of( box.indices, []( uint32 const index ) {
        return index < 8U;
    } ) );

    for ( auto triangle = 0UZ; triangle < box.indices.size( ); triangle += 3UZ )
    {
        auto const p0 = box.positions[ box.indices[ triangle ] ];
        auto const p1 = box.positions[ box.indices[ triangle + 1UZ ] ];
        auto const p2 = box.positions[ box.indices[ triangle + 2UZ ] ];

        // Counter-clockwise seen from outside: the normal points away from the center.
        auto const normal = glm::cross( p1 - p0, p2 - p0 );
        auto const center = ( p0 + p1 + p2 ) / 3.0F;
        EXPECT_GT( glm::dot( normal, center ), 0.0F ) << "triangle " << ( triangle / 3UZ );
    }
}

auto load_test_scene( ) -> Scene
{
    auto const spectra = load_standard_spectra( );
    EXPECT_TRUE( spectra.has_value( ) ) << spectra.error( ).error_message( );
    auto scene = test_scene( spectra.value( ) );
    EXPECT_TRUE( scene.has_value( ) ) << scene.error( ).error_message( );
    return scene.value_or( Scene{ } );
}

TEST( TestSceneTest, IsValid )
{
    auto const valid = validate_scene( load_test_scene( ) );
    EXPECT_TRUE( valid.has_value( ) ) << valid.error( ).error_message( );
}

TEST( TestSceneTest, BoxesStandOnTheFloor )
{
    auto const scene = load_test_scene( );
    ASSERT_GT( scene.instances.size( ), 1U );

    // The unit box's top and bottom faces are at z = +-0.5.
    auto const top
        = []( glm::mat4 const& m ) { return ( m * glm::vec4( 0.0F, 0.0F, 0.5F, 1.0F ) ).z; };
    auto const bottom
        = []( glm::mat4 const& m ) { return ( m * glm::vec4( 0.0F, 0.0F, -0.5F, 1.0F ) ).z; };

    EXPECT_NEAR( top( scene.instances.front( ).world_from_object ), 0.0F, tolerance ) << "floor";
    for ( auto index = 1UZ; index < scene.instances.size( ); ++index )
    {
        EXPECT_NEAR( bottom( scene.instances[ index ].world_from_object ), 0.0F, tolerance )
            << "box " << index;
    }
}

/// \brief Whether every triangle of `mesh` winds counterclockwise seen from outside, so its
///        normal points away from the (convex) mesh's center. The shaders rely on it to tell a
///        ray entering a surface from one leaving.
auto winds_outward( TriangleMesh const& mesh ) -> testing::AssertionResult
{
    auto center = glm::vec3( 0.0F );
    for ( auto const& position : mesh.positions )
    {
        center += position;
    }
    center /= static_cast< float32 >( mesh.positions.size( ) );

    for ( auto first = 0UZ; first + 2UZ < mesh.indices.size( ); first += 3UZ )
    {
        auto const& p0     = mesh.positions[ mesh.indices[ first ] ];
        auto const& p1     = mesh.positions[ mesh.indices[ first + 1UZ ] ];
        auto const& p2     = mesh.positions[ mesh.indices[ first + 2UZ ] ];
        auto const  normal = glm::cross( p1 - p0, p2 - p0 );
        if ( glm::dot( normal, ( ( p0 + p1 + p2 ) / 3.0F ) - center ) <= 0.0F )
        {
            return testing::AssertionFailure( )
                << "triangle " << ( first / 3UZ ) << " winds inward";
        }
    }
    return testing::AssertionSuccess( );
}

TEST( TestSceneTest, MeshesWindOutward )
{
    EXPECT_TRUE( winds_outward( unit_box_mesh( ) ) );
    EXPECT_TRUE( winds_outward( triangular_prism_mesh( ) ) );
}

TEST( TestSceneTest, BoxOnFloorHasTheRequestedSize )
{
    auto const transform = box_on_floor( { 1.0F, 2.0F }, { 0.5F, 2.0F, 3.0F }, 90.0F );

    auto const corner_a = glm::vec3( transform * glm::vec4( -0.5F, -0.5F, -0.5F, 1.0F ) );
    auto const corner_b = glm::vec3( transform * glm::vec4( +0.5F, +0.5F, +0.5F, 1.0F ) );
    auto const center   = ( corner_a + corner_b ) * 0.5F;

    EXPECT_NEAR( center.x, 1.0F, tolerance );
    EXPECT_NEAR( center.y, 2.0F, tolerance );
    EXPECT_NEAR( center.z, 1.5F, tolerance );

    // Turned 90 degrees, so the box's x size lies along y.
    EXPECT_NEAR( std::abs( corner_b.x - corner_a.x ), 2.0F, tolerance );
    EXPECT_NEAR( std::abs( corner_b.y - corner_a.y ), 0.5F, tolerance );
}

} // namespace
} // namespace ltb::ems
