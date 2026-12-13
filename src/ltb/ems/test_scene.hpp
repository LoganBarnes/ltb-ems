// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/scene.hpp"

namespace ltb::ems
{

/// \brief A box with sides of length 1, centered on the origin.
[[nodiscard( "Const computation" )]]
auto unit_box_mesh( ) -> TriangleMesh;

/// \brief Moves the unit box so it stands on the floor (z = 0) at `position` with the given
///        `size`, turned `turn_degrees` around the vertical axis.
[[nodiscard( "Const computation" )]]
auto box_on_floor( glm::vec2 position, glm::vec3 size, float32 turn_degrees ) -> glm::mat4;

/// \brief The placeholder scene used until the Blender scene of Phase 4: a floor (the first
///        instance) and colored boxes standing on it, one of them a mirror.
[[nodiscard( "Const computation" )]]
auto test_scene( ) -> Scene;

} // namespace ltb::ems
