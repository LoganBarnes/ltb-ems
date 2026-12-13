// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/spectrum.hpp"

namespace ltb::ems
{

/// \brief The spectrum of a tungsten-anode X-ray tube at `peak_kv`, as a shape with unit
///        integral (nm^-1), zero outside the energies it emits:
///
/// - Bremsstrahlung by Kramers' law: energy per unit photon energy proportional to
///   E_max - E (H. A. Kramers, Phil. Mag. 46, 836 (1923)).
/// - Tungsten K lines once the voltage passes the K edge (69.5 keV): K-alpha-2 57.98,
///   K-alpha-1 59.32 and K-beta-1 67.24 keV in the ratio 0.58 : 1 : 0.33 (X-ray Data
///   Booklet, LBNL), together 10% of the output (typical at 80 kV). They are widened to
///   0.3 keV (standard deviation) so the band's 401-sample grid resolves them.
/// - Filtered by `filter_thickness_m` of a material absorbing `filter_absorption_per_m`
///   (a tube's housing and added filtration; at least 2.5 mm of aluminum above 70 kV, IEC
///   60601-1-3).
[[nodiscard( "Const computation" )]]
auto xray_tube_spectrum(
    float32         peak_kv,
    Spectrum const& filter_absorption_per_m,
    float32         filter_thickness_m
) -> Spectrum;

/// \brief A narrow emission line at `frequency_hz` with a full width at half maximum of
///        `bandwidth_hz` (Gaussian), as a shape with unit integral over wavelength (nm^-1),
///        zero outside 5 standard deviations.
[[nodiscard( "Const computation" )]]
auto line_spectrum( float64 frequency_hz, float64 bandwidth_hz ) -> Spectrum;

/// \brief The integral of `spectrum` over its own table (trapezoid rule), in its units
///        times nm.
[[nodiscard( "Const computation" )]]
auto integral( Spectrum const& spectrum ) -> float64;

} // namespace ltb::ems
