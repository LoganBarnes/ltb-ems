// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/utils/types.hpp"

// external
#include <glm/glm.hpp>

// standard
#include <vector>

namespace ltb::ems
{

/// \brief An indexed triangle mesh (three indices per triangle, counter-clockwise when
///        seen from outside).
struct TriangleMesh
{
    std::vector< glm::vec3 > positions = { };
    std::vector< uint32 >    indices   = { };
};

/// \brief A box with sides of length 1, centered on the origin.
[[nodiscard( "Const computation" )]]
auto unit_box_mesh( ) -> TriangleMesh;

/// \brief Moves the unit box so it stands on the floor (z = 0) at `position` with the given
///        `size`, turned `turn_degrees` around the vertical axis.
[[nodiscard( "Const computation" )]]
auto box_on_floor( glm::vec2 position, glm::vec3 size, float32 turn_degrees ) -> glm::mat4;

/// \brief The placeholder scene of the skeleton: a floor (always first, `scene.rchit` gives
///        index 0 a checkerboard) and boxes standing on it, each a transformed unit box.
[[nodiscard( "Const computation" )]]
auto test_scene_transforms( ) -> std::vector< glm::mat4 >;

} // namespace ltb::ems
