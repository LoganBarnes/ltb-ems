"""Physical constants and conversions between the ways sources describe materials."""

import numpy as np

# CODATA 2018 (exact or recommended values).
PLANCK_EV_S = 4.135667696e-15
SPEED_OF_LIGHT_M_S = 299_792_458.0
HC_EV_M = PLANCK_EV_S * SPEED_OF_LIGHT_M_S  # 1.23984198e-6 eV m
CLASSICAL_ELECTRON_RADIUS_M = 2.8179403262e-15
AVOGADRO_PER_MOL = 6.02214076e23
VACUUM_PERMITTIVITY_F_M = 8.8541878128e-12

# Standard atomic weights, g/mol (IUPAC abridged values, 2021).
ATOMIC_WEIGHTS = {
    1: 1.008, 6: 12.011, 7: 14.007, 8: 15.999, 11: 22.990, 12: 24.305, 13: 26.982,
    14: 28.085, 15: 30.974, 16: 32.06, 17: 35.45, 19: 39.098, 20: 40.078, 26: 55.845,
    29: 63.546, 82: 207.2,
}

SYMBOLS = {
    1: "H", 6: "C", 7: "N", 8: "O", 11: "Na", 12: "Mg", 13: "Al", 14: "Si", 15: "P",
    16: "S", 17: "Cl", 19: "K", 20: "Ca", 26: "Fe", 29: "Cu", 82: "Pb",
}


def energy_ev(wavelength_m):
    return HC_EV_M / np.asarray(wavelength_m)


def wavelength_m(energy_ev_value):
    return HC_EV_M / np.asarray(energy_ev_value)


def frequency_hz(wavelength_m_value):
    return SPEED_OF_LIGHT_M_S / np.asarray(wavelength_m_value)


def index_from_permittivity(real, imaginary):
    """n + ik from relative permittivity real + i imaginary (imaginary >= 0 absorbs)."""
    root = np.sqrt(np.asarray(real) + 1j * np.asarray(imaginary))
    return root.real, np.abs(root.imag)


def k_from_attenuation(attenuation_per_m, wavelength_m_value):
    """The extinction coefficient for an intensity attenuation coefficient mu: k = mu lambda / 4 pi."""
    return np.asarray(attenuation_per_m) * np.asarray(wavelength_m_value) / (4.0 * np.pi)


def mass_fractions_from_formula(atoms):
    """Mass fractions from a formula given as {Z: atom count}."""
    masses = {z: count * ATOMIC_WEIGHTS[z] for z, count in atoms.items()}
    total = sum(masses.values())
    return {z: mass / total for z, mass in masses.items()}


def combine_fractions(parts):
    """Mass fractions of a mixture of compounds, given as [(mass fraction, {Z: fraction})]."""
    combined = {}
    for weight, fractions in parts:
        for z, fraction in fractions.items():
            combined[z] = combined.get(z, 0.0) + weight * fraction
    total = sum(combined.values())
    return {z: fraction / total for z, fraction in combined.items()}
