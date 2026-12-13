// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/utils/types.hpp"

// external
#include <glm/glm.hpp>

namespace ltb::ems
{

/// \brief Where a pinhole camera is and what it looks at. +z is up.
struct CameraView
{
    glm::vec3 eye      = { 7.0F, 0.0F, 3.5F };
    glm::vec3 look_at  = { 0.0F, 0.0F, 0.8F };
    glm::vec3 vertical = { 0.0F, 0.0F, 1.0F };

    /// \brief The vertical field of view, in radians.
    float32 fov_y = glm::radians( 45.0F );
};

/// \brief The push constants of `scene.rgen`, which must match it byte for byte.
struct TraceConstants
{
    glm::vec4 eye = { };

    /// \brief Scaled so `forward + x * right + y * up` is the direction through the point
    ///        (x, y) of the image, with x and y from -1 to 1 (y up).
    glm::vec4 forward = { };
    glm::vec4 right   = { };
    glm::vec4 up      = { };

    glm::vec4 direction_to_light = { };
};

static_assert( sizeof( TraceConstants ) == 80U, "Must match the push constants in scene.rgen" );

/// \brief A view circling the test scene at `angle` radians around the vertical axis.
[[nodiscard( "Const computation" )]]
auto orbit_view( float32 angle ) -> CameraView;

/// \brief The constants that trace `view` into an image of `image_size` pixels, lit from
///        `direction_to_light` (which doesn't have to be normalized).
[[nodiscard( "Const computation" )]]
auto make_trace_constants(
    CameraView const& view,
    glm::uvec2        image_size,
    glm::vec3         direction_to_light
) -> TraceConstants;

} // namespace ltb::ems
