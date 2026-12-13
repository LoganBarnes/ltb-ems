// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/camera.hpp"

// external
#include <glm/gtc/constants.hpp>

// standard
#include <algorithm>
#include <cmath>

namespace ltb::ems
{
namespace
{

constexpr auto min_distance_m = 0.5F;
constexpr auto max_distance_m = 100.0F;
constexpr auto zoom_per_step  = 0.9F;

/// \brief Keeps the camera from looking straight up or down, where "right" is undefined.
constexpr auto max_pitch = glm::half_pi< float32 >( ) - 0.01F;

constexpr auto min_fov_y = glm::radians( 10.0F );
constexpr auto max_fov_y = glm::radians( 100.0F );

} // namespace

auto to_view( OrbitCamera const& camera ) -> CameraView
{
    auto const horizontal = std::cos( camera.pitch );
    auto const offset     = glm::vec3(
        horizontal * std::cos( camera.yaw ),
        horizontal * std::sin( camera.yaw ),
        std::sin( camera.pitch )
    );

    auto view    = CameraView{ };
    view.eye     = camera.target + ( offset * camera.distance );
    view.look_at = camera.target;
    view.fov_y   = camera.fov_y;
    return view;
}

auto rotate( OrbitCamera camera, glm::vec2 const delta_radians ) -> OrbitCamera
{
    camera.yaw   = std::fmod( camera.yaw + delta_radians.x, glm::two_pi< float32 >( ) );
    camera.pitch = std::clamp( camera.pitch + delta_radians.y, -max_pitch, max_pitch );
    return camera;
}

auto turn( CameraView view, glm::vec2 const delta_radians ) -> CameraView
{
    auto const forward = glm::normalize( view.look_at - view.eye );
    auto const yaw     = std::atan2( forward.y, forward.x ) + delta_radians.x;
    auto const pitch   = std::clamp(
        std::asin( std::clamp( forward.z, -1.0F, 1.0F ) ) + delta_radians.y,
        -max_pitch,
        max_pitch
    );
    auto const horizontal = std::cos( pitch );

    view.look_at
        = view.eye
        + glm::
              vec3( horizontal * std::cos( yaw ), horizontal * std::sin( yaw ), std::sin( pitch ) );
    view.vertical = { 0.0F, 0.0F, 1.0F };
    return view;
}

auto zoom( CameraView view, float32 const steps ) -> CameraView
{
    view.fov_y = std::clamp( view.fov_y * std::pow( zoom_per_step, steps ), min_fov_y, max_fov_y );
    return view;
}

auto zoom( OrbitCamera camera, float32 const steps ) -> OrbitCamera
{
    camera.distance = std::
        clamp( camera.distance * std::pow( zoom_per_step, steps ), min_distance_m, max_distance_m );
    return camera;
}

auto make_trace_constants(
    RenderSettings const& settings,
    glm::uvec2 const      image_size,
    uint32 const          sample_index
) -> TraceConstants
{
    auto const& view    = settings.view;
    auto const  forward = glm::normalize( view.look_at - view.eye );
    auto const  right   = glm::normalize( glm::cross( forward, view.vertical ) );
    auto const  up      = glm::cross( right, forward );

    auto const half_height = std::tan( view.fov_y * 0.5F );
    auto const half_width  = half_height * static_cast< float32 >( image_size.x )
                          / static_cast< float32 >( image_size.y );

    return {
        .eye            = glm::vec4( view.eye, 1.0F ),
        .forward        = glm::vec4( forward, 0.0F ),
        .right          = glm::vec4( right * half_width, 0.0F ),
        .up             = glm::vec4( up * half_height, 0.0F ),
        .view_mode      = static_cast< uint32 >( settings.mode ),
        .sample_index   = sample_index,
        .exposure_scale = exposure_scale( settings.exposure_ev100 ),
        .aperture_m     = settings.aperture_m,
        .black_level    = glm::vec4( settings.black_level, 0.0F ),
    };
}

auto same_samples( RenderSettings const& a, RenderSettings const& b ) -> bool
{
    auto b_at_a_exposure           = b;
    b_at_a_exposure.exposure_ev100 = a.exposure_ev100;
    b_at_a_exposure.black_level    = a.black_level;
    return a == b_at_a_exposure;
}

auto exposure_scale( float32 const exposure_ev100 ) -> float32
{
    constexpr auto saturation_factor = 1.2F;
    return 1.0F / ( saturation_factor * std::exp2( exposure_ev100 ) );
}

} // namespace ltb::ems
