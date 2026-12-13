// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/scene.hpp"
#include "ltb/ems/spectral_data.hpp"

namespace ltb::ems
{

/// \brief A box with sides of length 1, centered on the origin.
[[nodiscard( "Const computation" )]]
auto unit_box_mesh( ) -> TriangleMesh;

/// \brief A prism with a triangular cross-section in the x-z plane (base along x at
///        z = -0.5, apex at z = +0.5) running along y, within the same bounds as the unit box.
[[nodiscard( "Const computation" )]]
auto triangular_prism_mesh( ) -> TriangleMesh;

/// \brief Moves the unit box (or prism) so it stands on the floor (z = 0) at `position` with the
/// given
///        `size`, turned `turn_degrees` around the vertical axis.
[[nodiscard( "Const computation" )]]
auto box_on_floor( glm::vec2 position, glm::vec3 size, float32 turn_degrees ) -> glm::mat4;

/// \brief The placeholder scene used until the Blender scene of Phase 4, in daylight: a
///        floor (the first instance) and boxes standing on it, colored with measured
///        ColorChecker reflectances, a polished aluminum pillar, a rough gold box, a green glass
///        box and a dense flint glass prism.
auto test_scene( StandardSpectra const& spectra ) -> utils::Result< Scene >;

} // namespace ltb::ems
