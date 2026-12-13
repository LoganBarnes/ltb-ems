// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/camera.hpp"

// standard
#include <cmath>

namespace ltb::ems
{

auto orbit_view( float32 const angle ) -> CameraView
{
    constexpr auto orbit_radius = 7.0F;
    constexpr auto eye_height   = 3.5F;

    auto view = CameraView{ };
    view.eye  = { orbit_radius * std::cos( angle ), orbit_radius * std::sin( angle ), eye_height };
    return view;
}

auto make_trace_constants(
    CameraView const& view,
    glm::uvec2 const  image_size,
    glm::vec3 const   direction_to_light
) -> TraceConstants
{
    auto const forward = glm::normalize( view.look_at - view.eye );
    auto const right   = glm::normalize( glm::cross( forward, view.vertical ) );
    auto const up      = glm::cross( right, forward );

    auto const half_height = std::tan( view.fov_y * 0.5F );
    auto const half_width  = half_height * static_cast< float32 >( image_size.x )
                          / static_cast< float32 >( image_size.y );

    return {
        .eye                = glm::vec4( view.eye, 1.0F ),
        .forward            = glm::vec4( forward, 0.0F ),
        .right              = glm::vec4( right * half_width, 0.0F ),
        .up                 = glm::vec4( up * half_height, 0.0F ),
        .direction_to_light = glm::vec4( glm::normalize( direction_to_light ), 0.0F ),
    };
}

} // namespace ltb::ems
