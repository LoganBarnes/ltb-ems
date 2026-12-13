// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/camera.hpp"

// external
#include <glm/gtc/constants.hpp>
#include <gtest/gtest.h>

// standard
#include <cmath>

namespace ltb::ems
{
namespace
{

constexpr auto tolerance = 1e-5F;

auto settings_for( CameraView const& view ) -> RenderSettings
{
    return { .view = view };
}

TEST( CameraTest, ForwardPointsAtTheTarget )
{
    auto const view = CameraView{ .eye = { 3.0F, 4.0F, 2.0F }, .look_at = { 0.0F, 0.0F, 2.0F } };
    auto const constants = make_trace_constants( settings_for( view ), { 100U, 100U }, 0U );

    EXPECT_NEAR( constants.forward.x, -0.6F, tolerance );
    EXPECT_NEAR( constants.forward.y, -0.8F, tolerance );
    EXPECT_NEAR( constants.forward.z, 0.0F, tolerance );
    EXPECT_EQ( constants.forward.w, 0.0F );
    EXPECT_EQ( constants.eye, glm::vec4( view.eye, 1.0F ) );
}

TEST( CameraTest, ImagePlaneAxesArePerpendicularAndScaledByTheFieldOfView )
{
    auto const view      = to_view( OrbitCamera{ .yaw = 0.7F } );
    auto const constants = make_trace_constants( settings_for( view ), { 640U, 480U }, 0U );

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

TEST( CameraTest, ConstantsCarryTheModeSampleAndExposure )
{
    auto settings           = settings_for( CameraView{ } );
    settings.mode           = ViewMode::Depth;
    settings.exposure_ev100 = 3.0F;

    auto const constants = make_trace_constants( settings, { 8U, 8U }, 17U );

    EXPECT_EQ( constants.view_mode, static_cast< uint32 >( ViewMode::Depth ) );
    EXPECT_EQ( constants.sample_index, 17U );
    EXPECT_FLOAT_EQ( constants.exposure_scale, exposure_scale( 3.0F ) );
}

TEST( CameraTest, ExposureMakesSaturationLuminanceWhite )
{
    // ISO 12232: at EV100, 1.2 * 2^EV100 cd m^-2 saturates.
    EXPECT_FLOAT_EQ( exposure_scale( 0.0F ), 1.0F / 1.2F );
    EXPECT_FLOAT_EQ( 1.2F * std::exp2( 15.0F ) * exposure_scale( 15.0F ), 1.0F );

    // One stop more halves the display value.
    EXPECT_FLOAT_EQ( exposure_scale( 11.0F ), exposure_scale( 10.0F ) * 0.5F );
}

TEST( OrbitCameraTest, EyeIsAtTheDistanceAndAnglesFromTheTarget )
{
    auto const camera = OrbitCamera{
        .target   = { 1.0F, 2.0F, 3.0F },
        .distance = 4.0F,
        .yaw      = 0.0F,
        .pitch    = 0.0F
    };
    auto const view = to_view( camera );

    EXPECT_NEAR( view.eye.x, 5.0F, tolerance );
    EXPECT_NEAR( view.eye.y, 2.0F, tolerance );
    EXPECT_NEAR( view.eye.z, 3.0F, tolerance );
    EXPECT_EQ( view.look_at, camera.target );

    auto const above = to_view( OrbitCamera{ .distance = 2.0F, .pitch = 0.5F } );
    EXPECT_NEAR( glm::distance( above.eye, above.look_at ), 2.0F, tolerance );
    EXPECT_NEAR( above.eye.z - above.look_at.z, 2.0F * std::sin( 0.5F ), tolerance );
}

TEST( OrbitCameraTest, DefaultMatchesTheDefaultView )
{
    auto const view = to_view( OrbitCamera{ } );

    // Close to `CameraView{ }`, which the camera started from before it could move.
    EXPECT_NEAR( glm::distance( view.eye, CameraView{ }.eye ), 0.0F, 0.05F );
}

TEST( OrbitCameraTest, PitchStopsShortOfStraightUpOrDown )
{
    auto const up   = rotate( OrbitCamera{ }, { 0.0F, 10.0F } );
    auto const down = rotate( OrbitCamera{ }, { 0.0F, -10.0F } );

    EXPECT_LT( up.pitch, glm::half_pi< float32 >( ) );
    EXPECT_GT( up.pitch, 1.5F );
    EXPECT_GT( down.pitch, -glm::half_pi< float32 >( ) );
    EXPECT_LT( down.pitch, -1.5F );

    // The image plane is still well defined.
    auto const constants = make_trace_constants( settings_for( to_view( up ) ), { 8U, 8U }, 0U );
    EXPECT_FALSE( glm::any( glm::isnan( constants.right ) ) );
}

TEST( OrbitCameraTest, ZoomScalesTheDistanceWithinLimits )
{
    auto const camera = OrbitCamera{ .distance = 10.0F };

    EXPECT_NEAR( zoom( camera, 1.0F ).distance, 9.0F, tolerance );
    EXPECT_NEAR( zoom( camera, -1.0F ).distance, 10.0F / 0.9F, 1e-4F );
    EXPECT_EQ( zoom( camera, 1000.0F ).distance, 0.5F );
    EXPECT_EQ( zoom( camera, -1000.0F ).distance, 100.0F );
}

TEST( CameraViewTest, TurnKeepsTheEyeAndTurnsAroundIt )
{
    auto const view = CameraView{ .eye = { 1.0F, 2.0F, 1.5F }, .look_at = { 1.0F, 5.0F, 1.5F } };

    // Looking along +y, a quarter turn to the left looks along -x.
    auto const left = turn( view, { glm::half_pi< float32 >( ), 0.0F } );
    EXPECT_EQ( left.eye, view.eye );
    auto const forward = glm::normalize( left.look_at - left.eye );
    EXPECT_NEAR( forward.x, -1.0F, 1e-5F );
    EXPECT_NEAR( forward.y, 0.0F, 1e-5F );
    EXPECT_NEAR( forward.z, 0.0F, 1e-5F );

    // Turning far up stops just short of straight up.
    auto const up = glm::normalize( turn( view, { 0.0F, 10.0F } ).look_at - view.eye );
    EXPECT_GT( up.z, 0.999F );
    EXPECT_LT( up.z, 1.0F );
}

TEST( CameraViewTest, ZoomScalesTheFieldOfViewWithinLimits )
{
    auto const view = CameraView{ .fov_y = glm::radians( 50.0F ) };
    EXPECT_NEAR( zoom( view, 1.0F ).fov_y, glm::radians( 45.0F ), 1e-5F );
    EXPECT_NEAR( zoom( view, 100.0F ).fov_y, glm::radians( 10.0F ), 1e-5F );
    EXPECT_NEAR( zoom( view, -100.0F ).fov_y, glm::radians( 100.0F ), 1e-5F );
}

TEST( RenderSettingsTest, AnyChangeMakesThemDifferent )
{
    auto const settings = RenderSettings{ };

    auto moved = settings;
    moved.view.eye += glm::vec3( 0.0F, 0.0F, 0.001F );

    auto other_mode = settings;
    other_mode.mode = ViewMode::Normals;

    auto brighter = settings;
    brighter.exposure_ev100 -= 1.0F;

    EXPECT_EQ( settings, RenderSettings{ } );
    EXPECT_NE( settings, moved );
    EXPECT_NE( settings, other_mode );
    EXPECT_NE( settings, brighter );
}

} // namespace
} // namespace ltb::ems
