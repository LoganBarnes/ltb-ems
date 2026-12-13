// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/band.hpp"
#include "ltb/ems/material_data.hpp"
#include "ltb/ems/scene.hpp"

namespace ltb::ems
{

/// \brief How a library material behaves in `band`, as the renderer's `Material`:
///
/// - With a measured (or modeled) reflectance across the band: diffuse, with it as albedo.
///   (For visible light, 400-700 nm must be covered; outside that the nearest known value
///   is used.)
/// - Otherwise with known n + ik across the band: a conductor (complex Fresnel reflection,
///   nothing transmitted) where it is metallic (k > 1 throughout) or absorbs within 1 mm
///   throughout (4 pi k / lambda > 1000 per m), such as glass in the thermal infrared or
///   lead in X-rays; else a dielectric absorbing 4 pi k / lambda per meter.
/// - With the band listed as unknown (e.g. bone, inside the body, in visible light):
///   diffuse grey, since it should never be seen.
///
/// Interpolated values are never used: a material without data or a stated reason is an
/// error. `roughness` is the GGX alpha in visible light (see `band_roughness`). Materials
/// that are diffuse in visible light but specular in `band` get 0.5 before that.
/// Dielectrics with an index within 1e-3 of 1 (X-rays) are smooth: an interface without
/// index contrast neither reflects nor bends light.
auto band_material( MaterialData const& data, Band const& band, float32 roughness )
    -> utils::Result< Material >;

/// \brief The roughness of a surface with GGX alpha `roughness` in visible light, in `band`.
///        Surfaces look smoother at longer wavelengths (the Rayleigh criterion: bumps much
///        smaller than the wavelength don't scatter it). Without measured surface heights
///        this assumes the bumps that make surfaces rough in visible light are 20 um to
///        1 mm: the same roughness up to 20 um, smooth from 1 mm, and log-linear between.
[[nodiscard( "Const computation" )]]
auto band_roughness( float32 roughness, Band const& band ) -> float32;

} // namespace ltb::ems
