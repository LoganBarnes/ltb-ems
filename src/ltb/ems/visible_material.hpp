// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/material_data.hpp"
#include "ltb/ems/scene.hpp"

namespace ltb::ems
{

/// \brief How a library material shows in visible light, as the renderer's `Material`:
///
/// - With a measured (or proxy) reflectance over the visible range: diffuse, with that
///   reflectance as its albedo.
/// - Otherwise with known n + ik: a conductor where k > 1 at 550 nm (metals), else a
///   dielectric absorbing 4 pi k / lambda per meter (Beer-Lambert).
/// - With the visible band listed as unknown (e.g. bone, inside the body): diffuse grey,
///   since it should never be seen.
///
/// Interpolated values are never used: a material without data or a stated reason is an
/// error. `roughness` is the GGX alpha for conductors and dielectrics.
auto visible_material( MaterialData const& data, float32 roughness ) -> utils::Result< Material >;

} // namespace ltb::ems
