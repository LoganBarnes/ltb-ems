"""Physical models that fill bands without measurements."""

import numpy as np

from . import physics
from .sources import MODEL, NIST_CITATION, HENKE_CITATION, Data, henke_compound, nist_mixture_k


def x_ray(fractions, density_kg_m3, composition_note):
    """n and k at X-ray wavelengths from elemental composition.

    Below 1.24 nm (above 1 keV), k comes from NIST's total attenuation by the mixture rule and n
    from Henke's f1 (taken as Z above 30 keV). From 1.24 nm to 30 nm both come from Henke's free
    atom scattering factors.
    """
    henke = henke_compound(fractions, density_kg_m3)
    nist_k = nist_mixture_k(fractions, density_kg_m3, composition_note)
    one_kev_m = physics.wavelength_m(1000.0)

    def hard(wavelengths_m):
        n, _ = henke(wavelengths_m)
        return n, nist_k(wavelengths_m)

    return [
        Data(
            f"Mixture rule over elemental attenuation, {NIST_CITATION}; n from {HENKE_CITATION}. "
            f"Composition: {composition_note}",
            MODEL,
            physics.wavelength_m(20e6),
            one_kev_m,
            hard,
        ),
        Data(f"Free-atom scattering factors, {HENKE_CITATION}. Composition: {composition_note}", MODEL, one_kev_m, 30e-9, henke),
    ]


def good_conductor(conductivity_s_m, min_wavelength_m, citation):
    """The low-frequency (Hagen-Rubens) limit of a metal: eps = 1 + i sigma / (eps0 omega).
    Valid when the frequency is far below the electrons' collision rate (far infrared and longer)."""

    def evaluate(wavelengths_m):
        omega = 2.0 * np.pi * physics.frequency_hz(wavelengths_m)
        return physics.index_from_permittivity(np.ones_like(omega), conductivity_s_m / (physics.VACUUM_PERMITTIVITY_F_M * omega))

    return Data(
        f"Hagen-Rubens limit, eps = 1 + i sigma / (eps0 omega), with DC conductivity {conductivity_s_m:.3g} S/m ({citation})",
        MODEL,
        min_wavelength_m,
        100.0,
        evaluate,
    )


def constant_dielectric(permittivity, loss_tangent, min_wavelength_m, max_wavelength_m, citation, kind=MODEL):
    """A dielectric whose permittivity and loss tangent don't change with frequency."""

    def evaluate(wavelengths_m):
        real = np.full_like(wavelengths_m, permittivity)
        return physics.index_from_permittivity(real, real * loss_tangent)

    return Data(
        f"Constant permittivity {permittivity:g} and loss tangent {loss_tangent:g} ({citation})",
        kind,
        min_wavelength_m,
        max_wavelength_m,
        evaluate,
    )


def graybody_reflectance(emissivity, min_wavelength_m, max_wavelength_m, reason):
    """Reflectance 1 - emissivity for an opaque surface assumed gray over a band."""

    def evaluate(wavelengths_m):
        return np.full_like(wavelengths_m, 1.0 - emissivity)

    return Data(f"Assumed graybody, emissivity {emissivity:g}: {reason}", MODEL, min_wavelength_m, max_wavelength_m, evaluate)
