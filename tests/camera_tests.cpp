// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/camera.hpp"

// external
#include <gtest/gtest.h>

// standard
#include <cmath>

namespace ltb::ems
{
namespace
{

constexpr auto tolerance = 1e-5F;

TEST( CameraTest, ForwardPointsAtTheTarget )
{
    auto const view = CameraView{ .eye = { 3.0F, 4.0F, 2.0F }, .look_at = { 0.0F, 0.0F, 2.0F } };
    auto const constants = make_trace_constants( view, { 100U, 100U }, { 0.0F, 0.0F, 1.0F } );

    EXPECT_NEAR( constants.forward.x, -0.6F, tolerance );
    EXPECT_NEAR( constants.forward.y, -0.8F, tolerance );
    EXPECT_NEAR( constants.forward.z, 0.0F, tolerance );
    EXPECT_EQ( constants.forward.w, 0.0F );
    EXPECT_EQ( constants.eye, glm::vec4( view.eye, 1.0F ) );
}

TEST( CameraTest, ImagePlaneAxesArePerpendicularAndScaledByTheFieldOfView )
{
    auto const view      = orbit_view( 0.7F );
    auto const size      = glm::uvec2{ 640U, 480U };
    auto const constants = make_trace_constants( view, size, { 0.0F, 0.0F, 1.0F } );

    auto const forward = glm::vec3( constants.forward );
    auto const right   = glm::vec3( constants.right );
    auto const up      = glm::vec3( constants.up );

    EXPECT_NEAR( glm::dot( forward, right ), 0.0F, tolerance );
    EXPECT_NEAR( glm::dot( forward, up ), 0.0F, tolerance );
    EXPECT_NEAR( glm::dot( right, up ), 0.0F, tolerance );

    auto const half_height = std::tan( view.fov_y * 0.5F );
    EXPECT_NEAR( glm::length( up ), half_height, tolerance );
    EXPECT_NEAR( glm::length( right ), half_height * 640.0F / 480.0F, tolerance );

    // Up is on the same side as the vertical axis, and right is to the right of forward.
    EXPECT_GT( up.z, 0.0F );
    EXPECT_GT( glm::dot( glm::cross( right, forward ), view.vertical ), 0.0F );
}

TEST( CameraTest, LightDirectionIsNormalized )
{
    auto const constants = make_trace_constants( CameraView{ }, { 8U, 8U }, { 0.0F, 3.0F, 4.0F } );

    EXPECT_NEAR( glm::length( glm::vec3( constants.direction_to_light ) ), 1.0F, tolerance );
    EXPECT_NEAR( constants.direction_to_light.y, 0.6F, tolerance );
    EXPECT_EQ( constants.direction_to_light.w, 0.0F );
}

TEST( CameraTest, OrbitKeepsItsDistanceAndHeight )
{
    auto const a = orbit_view( 0.0F );
    auto const b = orbit_view( 2.0F );

    EXPECT_NEAR( glm::length( glm::vec2( a.eye ) ), glm::length( glm::vec2( b.eye ) ), tolerance );
    EXPECT_EQ( a.eye.z, b.eye.z );
    EXPECT_EQ( a.look_at, b.look_at );
}

} // namespace
} // namespace ltb::ems
