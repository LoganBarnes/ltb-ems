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

    auto operator==( CameraView const& ) const -> bool = default;
};

/// \brief A camera that circles a target point, for mouse controls.
struct OrbitCamera
{
    glm::vec3 target = { 0.0F, 0.0F, 0.8F };

    /// \brief The distance from the target to the eye, in meters.
    float32 distance = 7.5F;

    /// \brief The angle around the vertical axis, in radians (0 looks along -x).
    float32 yaw = 0.0F;

    /// \brief The angle above the horizon, in radians.
    float32 pitch = 0.37F;

    /// \brief The vertical field of view, in radians.
    float32 fov_y = glm::radians( 45.0F );
};

/// \brief Where `camera` is and what it looks at.
[[nodiscard( "Const computation" )]]
auto to_view( OrbitCamera const& camera ) -> CameraView;

/// \brief Turns `camera` by `delta_radians` (x around the vertical axis, y up and down).
///        The pitch stays just short of straight up or down.
[[nodiscard( "Const computation" )]]
auto rotate( OrbitCamera camera, glm::vec2 delta_radians ) -> OrbitCamera;

/// \brief Moves `camera` closer (positive `steps`) or further away, by 10% per step. The
///        distance stays between 0.5 m and 100 m.
[[nodiscard( "Const computation" )]]
auto zoom( OrbitCamera camera, float32 steps ) -> OrbitCamera;

/// \brief Turns `view` where it stands by `delta_radians` (x to the left around the
///        vertical axis, y up), keeping its vertical axis +z. It stays just short of looking
///        straight up or down.
[[nodiscard( "Const computation" )]]
auto turn( CameraView view, glm::vec2 delta_radians ) -> CameraView;

/// \brief Narrows `view`'s field of view (positive `steps`) or widens it, by 10% per step,
///        between 10 and 100 degrees.
[[nodiscard( "Const computation" )]]
auto zoom( CameraView view, float32 steps ) -> CameraView;

/// \brief What each pixel shows.
enum class ViewMode : uint32
{
    /// \brief Light reaching the camera (path traced).
    Shaded,
    /// \brief The world-space normal of the first surface hit, as `normal * 0.5 + 0.5`.
    Normals,
    /// \brief The distance to the first surface hit: white up close, darker further away.
    Depth,
};

/// \brief Everything that determines the rendered image apart from the scene and its size.
///        Accumulated samples are discarded when any of it changes.
struct RenderSettings
{
    CameraView view = { };
    ViewMode   mode = ViewMode::Shaded;

    /// \brief The camera's exposure value at ISO 100 (15 suits a sunny day). Luminance of
    ///        1.2 * 2^EV100 cd m^-2 or more shows as white.
    float32 exposure_ev100 = 15.0F;

    /// \brief The width of the sensor, m, which blurs the image by diffraction (an Airy
    ///        pattern 1.22 lambda / D to its first dark ring). 0 for a perfect pinhole.
    float32 aperture_m = 0.0F;

    /// \brief Subtracted from each channel before the exposure, so the darkest part of the
    ///        scene shows as black: thermal cameras show their scene's range this way, as
    ///        everything at room temperature glows almost equally. 0 for visible light.
    glm::vec3 black_level = { 0.0F, 0.0F, 0.0F };

    auto operator==( RenderSettings const& ) const -> bool = default;
};

/// \brief Whether samples traced with `a` and `b` can be accumulated together: everything
///        but the exposure and black level, which only change how the average is shown, is
///        the same.
[[nodiscard( "Const computation" )]]
auto same_samples( RenderSettings const& a, RenderSettings const& b ) -> bool;

/// \brief The push constants of `scene.rgen`, which must match it byte for byte.
struct TraceConstants
{
    glm::vec4 eye = { };

    /// \brief Scaled so `forward + x * right + y * up` is the direction through the point
    ///        (x, y) of the image, with x and y from -1 to 1 (y up).
    glm::vec4 forward = { };
    glm::vec4 right   = { };
    glm::vec4 up      = { };

    uint32 view_mode = 0U;

    /// \brief How many samples are already accumulated (0 starts over).
    uint32 sample_index = 0U;

    /// \brief Multiplies luminance (cd m^-2) to give display values (1 is white).
    float32 exposure_scale = 1.0F;

    /// \brief `RenderSettings::aperture_m`.
    float32 aperture_m = 0.0F;

    /// \brief `RenderSettings::black_level` (w unused).
    glm::vec4 black_level = { };
};

static_assert( sizeof( TraceConstants ) == 96U, "Must match the push constants in scene.rgen" );

/// \brief The display value of 1 cd m^-2 at `exposure_ev100` (the saturation-based exposure
///        of ISO 12232: white is 1.2 * 2^EV100 cd m^-2).
[[nodiscard( "Const computation" )]]
auto exposure_scale( float32 exposure_ev100 ) -> float32;

/// \brief The constants that trace `settings` into an image of `image_size` pixels, adding
///        the sample after the first `sample_index`.
[[nodiscard( "Const computation" )]]
auto make_trace_constants(
    RenderSettings const& settings,
    glm::uvec2            image_size,
    uint32                sample_index
) -> TraceConstants;

} // namespace ltb::ems
