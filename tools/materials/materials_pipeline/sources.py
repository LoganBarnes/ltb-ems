"""Readers for the data sources. Each download is cached in `cache/` (not committed).

Every reader returns `Data`: what it is, where it came from, the wavelength range it applies
to, and a function giving n and k (or a reflectance) there.
"""

import html
import io
import re
import subprocess
import urllib.request
import zipfile
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

import numpy as np
import yaml

from . import physics

CACHE_DIR = Path(__file__).resolve().parent.parent / "cache"

# The kinds of data, from most to least trustworthy. Must match `ltb::ems::DataKind`.
MEASURED = "measured"  # Measurements (or evaluated tables built from them) of this material.
PROXY = "proxy"  # Measurements of a similar material standing in for this one.
MODEL = "model"  # A physical model or fit (e.g. Drude, Cole-Cole, free-atom scattering).
INTERPOLATED = "interpolated"  # No data: interpolated between neighbors.


@dataclass
class Data:
    citation: str
    kind: str
    min_wavelength_m: float
    max_wavelength_m: float
    # wavelengths (m) -> (n, k), or -> reflectance for reflectance data.
    evaluate: Callable[[np.ndarray], object]

    def clipped(self, min_wavelength_m, max_wavelength_m):
        """The same data, used over a narrower range."""
        return Data(
            self.citation,
            self.kind,
            max(self.min_wavelength_m, min_wavelength_m),
            min(self.max_wavelength_m, max_wavelength_m),
            self.evaluate,
        )


def download(url, name):
    """The cached file `name`, downloading it from `url` the first time."""
    path = CACHE_DIR / name
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        print(f"Downloading {url}")
        request = urllib.request.Request(url, headers={"User-Agent": "ltb-ems-materials"})
        with urllib.request.urlopen(request, timeout=120) as response:
            path.write_bytes(response.read())
    return path


def interpolate_log(wavelengths_m, table_wavelengths_m, values):
    """Linear interpolation in log wavelength."""
    return np.interp(np.log(wavelengths_m), np.log(table_wavelengths_m), values)


def interpolate_log_positive(wavelengths_m, table_wavelengths_m, values):
    """Interpolation in log wavelength and log value, for values spanning decades (k)."""
    values = np.asarray(values, dtype=float)
    if np.all(values > 0.0):
        return np.exp(interpolate_log(wavelengths_m, table_wavelengths_m, np.log(values)))
    return interpolate_log(wavelengths_m, table_wavelengths_m, values)


def strip_html(text):
    return " ".join(html.unescape(re.sub(r"<[^>]+>", "", text)).split())


# --- refractiveindex.info ------------------------------------------------------------------

REFRACTIVEINDEX_URL = "https://github.com/polyanskiy/refractiveindex.info-database.git"


def refractiveindex_checkout():
    """A shallow clone of the refractiveindex.info database (M. N. Polyanskiy, CC0 1.0)."""
    path = CACHE_DIR / "refractiveindex"
    if not path.exists():
        subprocess.run(["git", "clone", "--depth", "1", "--quiet", REFRACTIVEINDEX_URL, str(path)], check=True)
    return path


def refractiveindex_commit():
    path = refractiveindex_checkout()
    return subprocess.run(
        ["git", "-C", str(path), "rev-parse", "--short", "HEAD"], check=True, capture_output=True, text=True
    ).stdout.strip()


def _formula(kind, coefficients, wavelength_um):
    c = np.asarray(coefficients, dtype=float)
    lam = np.asarray(wavelength_um, dtype=float)
    if kind == 1:  # Sellmeier: n^2 - 1 = C1 + sum C_i lam^2 / (lam^2 - C_i+1^2)
        n2 = 1.0 + c[0] + sum(c[i] * lam**2 / (lam**2 - c[i + 1] ** 2) for i in range(1, len(c) - 1, 2))
        return np.sqrt(n2)
    if kind == 2:  # Sellmeier-2: n^2 - 1 = C1 + sum C_i lam^2 / (lam^2 - C_i+1)
        n2 = 1.0 + c[0] + sum(c[i] * lam**2 / (lam**2 - c[i + 1]) for i in range(1, len(c) - 1, 2))
        return np.sqrt(n2)
    if kind == 5:  # Cauchy: n = C1 + sum C_i lam^C_i+1
        return c[0] + sum(c[i] * lam ** c[i + 1] for i in range(1, len(c) - 1, 2))
    raise ValueError(f"Unsupported refractiveindex.info formula {kind}")


def refractiveindex(path, kind=MEASURED, note=""):
    """n and k from a refractiveindex.info file (`path` under database/data)."""
    document = yaml.safe_load((refractiveindex_checkout() / "database" / "data" / path).read_text())
    citation = strip_html(document["REFERENCES"]).replace(" .", ".")
    n_table = k_table = None
    n_formula = None
    ranges = []
    for entry in document["DATA"]:
        entry_type = entry["type"]
        if entry_type.startswith("tabulated"):
            rows = np.array([[float(v) for v in line.split()] for line in entry["data"].strip().splitlines()])
            lam_m = rows[:, 0] * 1e-6
            ranges.append((lam_m.min(), lam_m.max()))
            if entry_type == "tabulated nk":
                n_table, k_table = (lam_m, rows[:, 1]), (lam_m, rows[:, 2])
            elif entry_type == "tabulated n":
                n_table = (lam_m, rows[:, 1])
            elif entry_type == "tabulated k":
                k_table = (lam_m, rows[:, 1])
        elif entry_type.startswith("formula"):
            low, high = (float(v) for v in str(entry["wavelength_range"]).split())
            coefficients = [float(v) for v in str(entry["coefficients"]).split()]
            n_formula = (int(entry_type.split()[1]), coefficients)
            ranges.append((low * 1e-6, high * 1e-6))
    if n_table is None and n_formula is None:
        raise ValueError(f"{path} has no refractive index")
    low = max(r[0] for r in ranges)
    high = min(r[1] for r in ranges)

    def evaluate(wavelengths_m):
        if n_formula is not None:
            n = _formula(n_formula[0], n_formula[1], wavelengths_m * 1e6)
        else:
            n = interpolate_log(wavelengths_m, *n_table)
        k = interpolate_log_positive(wavelengths_m, *k_table) if k_table is not None else np.zeros_like(n)
        return n, k

    description = f"{citation} (refractiveindex.info, {path}){note}"
    return Data(description, kind, low, high, evaluate)


# --- NIST X-ray mass attenuation (Hubbell and Seltzer) --------------------------------------

NIST_URL = "https://physics.nist.gov/PhysRefData/XrayMassCoef"
NIST_CITATION = (
    "J. H. Hubbell and S. M. Seltzer, Tables of X-Ray Mass Attenuation Coefficients and Mass "
    "Energy-Absorption Coefficients, NIST Standard Reference Database 126 (1996)"
)


def nist_element_attenuation(z):
    """(energies eV, mu/rho cm^2/g) for element `z`, with absorption edges as repeated energies."""
    text = download(f"{NIST_URL}/ElemTab/z{z:02d}.html", f"nist/z{z:02d}.html").read_text(encoding="latin-1")
    block = re.search(r"<PRE>(.*?)</PRE>", text, re.S | re.I).group(1)
    energies, attenuation = [], []
    for line in strip_html_lines(block):
        fields = line.split()
        numbers = [f for f in fields if re.match(r"^[0-9.]+E[+-][0-9]+$", f)]
        if len(numbers) == 3:
            energies.append(float(numbers[0]) * 1e6)
            attenuation.append(float(numbers[1]))
    return np.array(energies), np.array(attenuation)


def strip_html_lines(block):
    return [html.unescape(re.sub(r"<[^>]+>", "", line)) for line in block.splitlines()]


def nist_compositions():
    """Materials in NIST's Table 2: name -> (density kg/m^3, {Z: mass fraction})."""
    text = download(f"{NIST_URL}/tab2.html", "nist/tab2.html").read_text(encoding="latin-1")
    lines = [" ".join(html.unescape(re.sub(r"<[^>]+>", " ", line)).replace("\xa0", " ").split()) for line in text.splitlines()]
    lines = [line for line in lines if line]
    materials = {}
    index = 0
    while index < len(lines):
        if index + 3 < len(lines) and re.match(r"^[0-9.]+E[+-][0-9]+$", lines[index + 3] or "") and re.match(r"^0\.[0-9]+$", lines[index + 1]):
            name = lines[index]
            density = float(lines[index + 3]) * 1000.0
            fractions = {}
            index += 4
            while index < len(lines) and re.match(r"^[0-9]+: [0-9.]+$", lines[index]):
                z, fraction = lines[index].split(": ")
                fractions[int(z)] = float(fraction)
                index += 1
            materials[name] = (density, fractions)
        else:
            index += 1
    return materials


def _interpolate_attenuation(energies, values, energy):
    """Log-log interpolation in a NIST table, taking the value above an edge at the edge."""
    index = np.clip(np.searchsorted(energies, energy, side="right") - 1, 0, len(energies) - 2)
    e0, e1 = energies[index], energies[index + 1]
    v0, v1 = values[index], values[index + 1]
    t = (np.log(energy) - np.log(e0)) / (np.log(e1) - np.log(e0))
    return np.exp(np.log(v0) + t * (np.log(v1) - np.log(v0)))


def nist_edges_m(fractions):
    """The wavelengths of the absorption edges of the elements in `fractions`."""
    edges = []
    for z in fractions:
        energies, _ = nist_element_attenuation(z)
        repeated = energies[1:][np.diff(energies) == 0.0]
        edges.extend(physics.wavelength_m(repeated))
    return np.array(sorted(edges))


def nist_mixture_k(fractions, density_kg_m3, name):
    """k from total attenuation (with coherent scattering) by the mixture rule, 1 keV - 20 MeV."""
    tables = {z: nist_element_attenuation(z) for z in fractions}

    def evaluate(wavelengths_m):
        energy = physics.energy_ev(wavelengths_m)
        mass_attenuation_cm2_g = sum(fraction * _interpolate_attenuation(*tables[z], energy) for z, fraction in fractions.items())
        attenuation_per_m = mass_attenuation_cm2_g * 0.1 * density_kg_m3
        return physics.k_from_attenuation(attenuation_per_m, wavelengths_m)

    return evaluate


# --- Henke atomic scattering factors ----------------------------------------------------------

HENKE_CITATION = (
    "B. L. Henke, E. M. Gullikson and J. C. Davis, X-ray interactions: photoabsorption, "
    "scattering, transmission, and reflection at E = 50-30000 eV, Z = 1-92, At. Data Nucl. Data "
    "Tables 54, 181-342 (1993), updated tables from CXRO (henke.lbl.gov)"
)


def henke_element(z):
    """(energies eV, f1, f2) for element `z`, 10 eV - 30 keV (f1 missing at the lowest energies)."""
    symbol = physics.SYMBOLS[z].lower()
    text = download(f"https://henke.lbl.gov/optical_constants/sf/{symbol}.nff", f"henke/{symbol}.nff").read_text()
    rows = np.array([[float(v) for v in line.split()] for line in text.splitlines()[1:] if line.strip()])
    return rows[:, 0], rows[:, 1], rows[:, 2]


def henke_compound(fractions, density_kg_m3):
    """n and k of a compound from free-atom scattering factors (valid away from edges, above ~30 eV).

    n = 1 - (r_e lambda^2 / 2 pi) sum N_i (f1_i - i f2_i), with N_i atoms per m^3. Above
    30 keV, f1 is taken as Z (its high-energy limit), with f2 from the 30 keV value scaled as
    E^-2 (only used for n; k there comes from NIST).
    """
    tables = {z: henke_element(z) for z in fractions}
    densities = {
        z: density_kg_m3 * fraction * physics.AVOGADRO_PER_MOL / (physics.ATOMIC_WEIGHTS[z] * 1e-3)
        for z, fraction in fractions.items()
    }

    def evaluate(wavelengths_m):
        energy = physics.energy_ev(wavelengths_m)
        f1_sum = np.zeros_like(energy)
        f2_sum = np.zeros_like(energy)
        for z, (energies, f1, f2) in tables.items():
            valid = f1 > -9000.0
            f1_at = np.interp(np.log(energy), np.log(energies[valid]), f1[valid], right=float(z))
            f2_at = np.exp(np.interp(np.log(energy), np.log(energies), np.log(np.maximum(f2, 1e-30))))
            f2_at = np.where(energy > energies[-1], f2[-1] * (energies[-1] / energy) ** 2, f2_at)
            f1_sum += densities[z] * f1_at
            f2_sum += densities[z] * f2_at
        scale = physics.CLASSICAL_ELECTRON_RADIUS_M * wavelengths_m**2 / (2.0 * np.pi)
        return 1.0 - scale * f1_sum, scale * f2_sum

    return evaluate


# --- Gabriel tissue dielectric properties -----------------------------------------------------

GABRIEL_URL = "https://webnir.eu/04-Dosimetry/04-Gabriel.php?lang=gb"
GABRIEL_CITATION = (
    "S. Gabriel, R. W. Lau and C. Gabriel, The dielectric properties of biological tissues: III. "
    "Parametric models for the dielectric spectrum of tissues, Phys. Med. Biol. 41, 2271 (1996); "
    "four-pole Cole-Cole parameters from IFAC-CNR (webnir.eu, CC BY 4.0), valid 10 Hz - 100 GHz"
)


def gabriel_parameters(tissue):
    """(eps_inf, sigma_i S/m, [(delta_eps, tau s, alpha)] x 4) for `tissue` (e.g. "Muscle")."""
    text = download(GABRIEL_URL, "gabriel.html").read_text(encoding="utf-8", errors="replace")
    text = re.sub(r"<script.*?</script>", "", text, flags=re.S)
    cells_text = html.unescape(re.sub(r"<[^>]+>", "|", text))
    for line in cells_text.splitlines():
        cells = [c.strip() for c in line.split("|") if c.strip()]
        if len(cells) == 15 and cells[0] == tissue:
            values = [float(c) for c in cells[1:]]
            units = [1e-12, 1e-9, 1e-6, 1e-3]  # ps, ns, us, ms
            poles = [(values[2 + 3 * i], values[3 + 3 * i] * units[i], values[4 + 3 * i]) for i in range(4)]
            return values[0], values[1], poles
    raise ValueError(f"No Gabriel parameters for '{tissue}'")


def gabriel(tissue):
    eps_inf, sigma, poles = gabriel_parameters(tissue)

    def evaluate(wavelengths_m):
        omega = 2.0 * np.pi * physics.frequency_hz(wavelengths_m)
        # Engineering convention: eps = eps' - j eps''.
        eps = eps_inf + sigma / (1j * omega * physics.VACUUM_PERMITTIVITY_F_M)
        for delta, tau, alpha in poles:
            if delta > 0.0:
                eps = eps + delta / (1.0 + (1j * omega * tau) ** (1.0 - alpha))
        return physics.index_from_permittivity(eps.real, -eps.imag)

    # 100 GHz to 10 Hz.
    return Data(f"{GABRIEL_CITATION}: '{tissue}'", MODEL, physics.SPEED_OF_LIGHT_M_S / 100e9, physics.SPEED_OF_LIGHT_M_S / 10.0, evaluate)


# --- ITU-R P.2040 building materials ----------------------------------------------------------

ITU_CITATION = (
    "Recommendation ITU-R P.2040-4 (09/2025), Effects of building materials and structures on "
    "radiowave propagation above about 100 MHz, Table 3: relative permittivity a f^b and "
    "conductivity c f^d (f in GHz)"
)

# Material class -> rows of (a, b, c, d, low GHz, high GHz), transcribed from Table 3.
ITU_TABLE_3 = {
    "Concrete": [(5.24, 0.0, 0.0462, 0.7822, 1.0, 100.0), (5.17, 0.0, 0.0145, 1.0900, 110.0, 330.0)],
    "Plasterboard": [(2.73, 0.0, 0.0085, 0.9395, 1.0, 100.0), (2.56, 0.0, 0.0001, 1.7799, 110.0, 330.0)],
    "Wood": [(1.99, 0.0, 0.0047, 1.0718, 0.001, 100.0), (1.82, 0.0, 0.0040, 1.0761, 110.0, 330.0)],
    "Glass": [(6.31, 0.0, 0.0036, 1.3394, 0.1, 100.0), (5.79, 0.0, 0.0004, 1.658, 220.0, 450.0)],
    "Ceiling board": [(1.48, 0.0, 0.0011, 1.0750, 1.0, 100.0), (1.52, 0.0, 0.0029, 1.029, 220.0, 450.0)],
    "Vinyl tile": [(3.62, 0.0, 0.0051, 0.8422, 1.0, 40.0)],
}


def itu_p2040(material_class, extrapolate_below_ghz=None, kind=MODEL, note=""):
    """n and k from ITU-R P.2040 Table 3. Uses the first row below 100 GHz and the higher one
    above; `extrapolate_below_ghz` extends the lowest row's model down to that frequency."""
    rows = ITU_TABLE_3[material_class]
    low_ghz = extrapolate_below_ghz if extrapolate_below_ghz is not None else rows[0][4]
    high_ghz = rows[-1][5]

    def evaluate(wavelengths_m):
        f_ghz = physics.frequency_hz(wavelengths_m) * 1e-9
        real = np.empty_like(f_ghz)
        imaginary = np.empty_like(f_ghz)
        for index, f in enumerate(f_ghz):
            row = rows[0] if (len(rows) == 1 or f <= rows[0][5] or f < rows[1][4]) else rows[1]
            a, b, c, d = row[:4]
            real[index] = a * f**b
            imaginary[index] = 17.98 * c * f**d / f  # equation (59)
        return physics.index_from_permittivity(real, imaginary)

    extrapolated = "" if extrapolate_below_ghz is None else f", extrapolated below {rows[0][4]:g} GHz"
    citation = f"{ITU_CITATION}: '{material_class}'{extrapolated}{note}"
    return Data(citation, kind, physics.SPEED_OF_LIGHT_M_S / (high_ghz * 1e9), physics.SPEED_OF_LIGHT_M_S / (low_ghz * 1e9), evaluate)


# --- USGS Spectral Library ------------------------------------------------------------------

USGS_URL = (
    "https://www.sciencebase.gov/catalog/file/get/586e8c88e4b0f5ce109fccae"
    "?f=__disk__a7%2F4f%2F91%2Fa74f913e0b7d1b8123ad059e52506a02b75a2832"
)
USGS_CITATION = (
    "R. F. Kokaly et al., USGS Spectral Library Version 7, U.S. Geological Survey Data Series "
    "1035 (2017), doi:10.3133/ds1035 (public domain)"
)
USGS_WAVELENGTHS = {
    "ASDFR": "splib07a_Wavelengths_ASD_0.35-2.5_microns_2151_ch.txt",
    "BECK": "splib07a_Wavelengths_BECK_Beckman_0.2-3.0_microns.txt",
}


def _usgs_column(archive, member_suffix):
    names = [n for n in archive.namelist() if n.endswith(member_suffix) and "errorbars" not in n]
    if len(names) != 1:
        raise ValueError(f"Expected one USGS file ending '{member_suffix}', found {names}")
    lines = archive.read(names[0]).decode("latin-1").splitlines()
    return np.array([float(line) for line in lines[1:] if line.strip()])


def usgs_reflectance(spectrum, note=""):
    """Directional-hemispherical reflectance from the USGS library (`spectrum` is the file name
    without `splib07a_` and `.txt`). Bad channels are dropped; spectra are smoothed to 5 nm."""
    with zipfile.ZipFile(download(USGS_URL, "usgs/ASCIIdata_splib07a.zip")) as archive:
        instrument = next(key for key in USGS_WAVELENGTHS if f"_{key}" in spectrum)
        wavelengths_um = _usgs_column(archive, USGS_WAVELENGTHS[instrument])
        values = _usgs_column(archive, f"splib07a_{spectrum}.txt")
    valid = (values > -1.0) & (values < 2.0)
    lam_m = wavelengths_um[valid] * 1e-6
    reflectance = values[valid]
    order = np.argsort(lam_m)
    lam_m, reflectance = lam_m[order], reflectance[order]

    def evaluate(wavelengths_m):
        # Average over 5 nm around each wavelength (the ASD's bandpass is 3-10 nm).
        smoothed = np.empty_like(wavelengths_m)
        for index, wavelength in enumerate(wavelengths_m):
            window = np.abs(lam_m - wavelength) <= 2.5e-9
            smoothed[index] = reflectance[window].mean() if window.any() else np.interp(wavelength, lam_m, reflectance)
        return np.clip(smoothed, 0.0, 1.0)

    return Data(f"{USGS_CITATION}: {spectrum}{note}", MEASURED, lam_m.min(), lam_m.max(), evaluate)
