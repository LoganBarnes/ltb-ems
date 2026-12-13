"""Builds the material library in `res/materials` from published data.

For each material it writes `<id>.csv`, the complex refractive index n + ik on a log grid
from 10 pm (X-rays) to 10 m (radio), and, where measured, `<id>_reflectance.csv`, its diffuse
reflectance. Every sample names its source, and each source is marked measured, proxy (data
for a similar material), model, or interpolated (no data). `res/materials/README.md` is a
generated summary of which source covers which band.

Sources (downloaded into `cache/`, which is not committed):
- refractiveindex.info database (M. N. Polyanskiy, CC0 1.0): optical constants.
- NIST SRD 126 (Hubbell and Seltzer): X-ray mass attenuation; Table 2 compositions.
- CXRO Henke tables: X-ray atomic scattering factors.
- USGS Spectral Library v7 (public domain): measured reflectance.
- ITU-R P.2040-4 Table 3: building material permittivity (transcribed in sources.py).
- Gabriel et al. 1996 via IFAC-CNR (CC BY 4.0): tissue permittivity.
- Assumptions are labeled where they are made (materials.py).

Run with `uv run python generate_materials.py`.
"""

import csv
from pathlib import Path

import numpy as np

from materials_pipeline import physics
from materials_pipeline.materials import COLORCHECKER_SKIN, scene_materials
from materials_pipeline.models import x_ray
from materials_pipeline.sources import (
    INTERPOLATED,
    MEASURED,
    PROXY,
    Data,
    nist_edges_m,
    refractiveindex_commit,
)

ROOT = Path(__file__).resolve().parents[2]
OUTPUT_DIR = ROOT / "res" / "materials"

MIN_WAVELENGTH_M = 1e-11
MAX_WAVELENGTH_M = 10.0
SAMPLES_PER_DECADE = 100

INTERPOLATED_CITATION = "No data: interpolated in log wavelength between the neighboring sources"

# The bands the summary reports, and wavelengths in them that must have data. Matches the
# checks in tests/unit/material_data_tests.cpp.
BANDS = [
    ("X-ray", 1e-11, 1e-8, [1e-11, 2e-11, 5e-11, 1e-10]),  # 124, 62, 25, 12 keV
    ("ultraviolet", 1e-8, 380e-9, []),
    ("visible", 380e-9, 780e-9, [450e-9, 550e-9, 650e-9]),
    ("near infrared", 780e-9, 3e-6, []),
    ("mid infrared", 3e-6, 8e-6, []),
    ("thermal infrared", 8e-6, 14e-6, [10e-6]),
    ("far infrared", 14e-6, 1e-3, []),
    ("microwave", 1e-3, 1.0, [physics.SPEED_OF_LIGHT_M_S / 2.45e9]),  # Microwave oven.
    ("radio", 1.0, 10.0, [physics.SPEED_OF_LIGHT_M_S / 100e6]),  # FM.
]


def grid(edges_m):
    """The log grid, plus points just either side of each absorption edge."""
    decades = np.log10(MAX_WAVELENGTH_M / MIN_WAVELENGTH_M)
    base = MIN_WAVELENGTH_M * 10.0 ** (np.arange(int(round(decades * SAMPLES_PER_DECADE)) + 1) / SAMPLES_PER_DECADE)
    edges_m = edges_m[(edges_m > MIN_WAVELENGTH_M) & (edges_m < MAX_WAVELENGTH_M)]
    points = np.concatenate([base, edges_m * (1.0 - 1e-4), edges_m * (1.0 + 1e-4)])
    # Unique once written with 7 significant digits.
    return np.unique(np.array([float(f"{p:.6e}") for p in points]))


def fill(wavelengths_m, sources):
    """n, k and the index of the source of each sample (0 means interpolated)."""
    n = np.full_like(wavelengths_m, np.nan)
    k = np.full_like(wavelengths_m, np.nan)
    source = np.zeros(len(wavelengths_m), dtype=int)
    for index, data in enumerate(sources, start=1):
        covered = (source == 0) & (wavelengths_m >= data.min_wavelength_m) & (wavelengths_m <= data.max_wavelength_m)
        if covered.any():
            n[covered], k[covered] = data.evaluate(wavelengths_m[covered])
            source[covered] = index
    known = source > 0
    if not known.any():
        raise ValueError("No data at all")
    log_lambda = np.log(wavelengths_m)
    n[~known] = np.interp(log_lambda[~known], log_lambda[known], n[known])
    log_k = np.log(np.maximum(k[known], 1e-30))
    k[~known] = np.exp(np.interp(log_lambda[~known], log_lambda[known], log_k))
    if np.any(~np.isfinite(n)) or np.any(~np.isfinite(k)) or np.any(n <= 0.0) or np.any(k < 0.0):
        raise ValueError("Non-physical refractive index")
    return n, k, source


def reflectance_samples(sources):
    """Reflectance sampled every 5 nm below 3 um and 50 per decade above, within each source."""
    rows = []
    for index, data in enumerate(sources, start=1):
        low, high = data.min_wavelength_m, data.max_wavelength_m
        if high <= 3e-6:
            start = np.ceil(low / 5e-9) * 5e-9
            wavelengths = np.arange(start, high + 1e-12, 5e-9)
        else:
            count = max(2, int(np.ceil(np.log10(high / low) * 50)) + 1)
            wavelengths = np.geomspace(low, high, count)
        values = data.evaluate(wavelengths)
        rows.extend((w, r, index) for w, r in zip(wavelengths, values))
    rows.sort()
    # Where two sources meet at the same wavelength, keep the first.
    unique = []
    for row in rows:
        if not unique or float(f"{row[0] * 1e9:.6e}") > float(f"{unique[-1][0] * 1e9:.6e}"):
            unique.append(row)
    return unique


def header(material, sources, extra):
    lines = [
        f"# name: {material.name}",
        f"# density_kg_m3: {material.density_kg_m3:g}",
        f"# composition: {material.composition_note}",
        *extra,
        *(f"# unknown_band: {band}: {reason}" for band, reason in material.unknown_bands.items()),
        f"# source 0 ({INTERPOLATED}): {INTERPOLATED_CITATION}",
    ]
    lines.extend(f"# source {index} ({data.kind}): {data.citation}" for index, data in enumerate(sources, start=1))
    lines.append("# Generated by tools/materials/generate_materials.py; do not edit.")
    return lines


def write_csv(path, comment_lines, columns, rows):
    with path.open("w", newline="") as file:
        for line in comment_lines:
            file.write(line + "\n")
        writer = csv.writer(file, lineterminator="\n")
        writer.writerow(columns)
        writer.writerows(rows)
    print(f"Wrote {path.relative_to(ROOT)}")


def colorchecker_light_skin():
    path = ROOT / "res" / "spectra" / "colorchecker_babelcolor.csv"
    lines = [line for line in path.read_text().splitlines() if line and not line.startswith("#")]
    names = lines[0].split(",")
    rows = np.array([[float(v) for v in line.split(",")] for line in lines[1:]])
    lam_m = rows[:, 0] * 1e-9
    values = rows[:, names.index(COLORCHECKER_SKIN)]
    return Data(
        "BabelColor average reflectance of the ColorChecker 'light skin' patch (res/spectra), standing in for "
        "light skin (the patch was made to match it)",
        PROXY,
        lam_m.min(),
        lam_m.max(),
        lambda wavelengths: np.interp(wavelengths, lam_m, values),
    )


def kinds_in_band(wavelengths_m, source, sources, low, high):
    """The sources used in a band, as 'kind [index]' strings."""
    inside = (wavelengths_m >= low) & (wavelengths_m < high)
    used = sorted(set(source[inside].tolist()))
    labels = []
    for index in used:
        kind = INTERPOLATED if index == 0 else sources[index - 1].kind
        labels.append(f"{kind} [{index}]")
    return ", ".join(labels) if labels else "-"


def reflectance_in_band(rows, sources, low, high):
    used = sorted({index for w, _, index in rows if low <= w < high})
    return ", ".join(f"{sources[index - 1].kind} [r{index}]" for index in used) if used else "-"


def check_coverage(material, wavelengths_m, source, all_sources, reflectance_rows):
    """Every required wavelength has measured, proxy or model data (n, k or reflectance), or a
    stated reason in `unknown_bands`."""
    problems = []
    for band, _, _, required in BANDS:
        if band in material.unknown_bands:
            continue
        for wavelength in required:
            index = int(np.argmin(np.abs(np.log(wavelengths_m / wavelength))))
            has_index = source[index] > 0
            has_reflectance = any(abs(np.log(w / wavelength)) < 0.05 for w, _, _ in reflectance_rows)
            if not (has_index or has_reflectance):
                problems.append(f"{material.id}: no data in the {band} band at {wavelength:.3g} m")
    return problems


def main():
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)
    commit = refractiveindex_commit()
    skin = colorchecker_light_skin()
    summary = [
        "# Material library",
        "",
        "Generated by `tools/materials/generate_materials.py`; do not edit. Each material has `<id>.csv`",
        "(complex refractive index n + ik, 10 pm to 10 m) and, where measured, `<id>_reflectance.csv`",
        "(diffuse reflectance). The tables below say where each band's values come from: the",
        "numbers are the sources in each file's header (`r` for the reflectance file).",
        "",
        "- **measured**: measurements of this material.",
        "- **proxy**: measurements of a similar material standing in for it.",
        "- **model**: a physical model or fit.",
        "- **interpolated**: no data; interpolated between neighbors. Don't trust these bands.",
        "",
        f"refractiveindex.info database commit: `{commit}`.",
        "",
    ]
    problems = []
    for material in scene_materials(skin):
        edges = nist_edges_m(material.fractions)
        sources = x_ray(material.fractions, material.density_kg_m3, material.composition_note) + material.optical
        wavelengths = grid(edges)
        n, k, source = fill(wavelengths, sources)
        write_csv(
            OUTPUT_DIR / f"{material.id}.csv",
            header(material, sources, [f"# refractiveindex_commit: {commit}"]),
            ["wavelength_nm", "n", "k", "source"],
            [(f"{w * 1e9:.6e}", f"{a:.6e}", f"{b:.6e}", s) for w, a, b, s in zip(wavelengths, n, k, source)],
        )
        rows = reflectance_samples(material.reflectance)
        if rows:
            write_csv(
                OUTPUT_DIR / f"{material.id}_reflectance.csv",
                header(material, material.reflectance, []),
                ["wavelength_nm", "reflectance", "source"],
                [(f"{w * 1e9:.6e}", f"{r:.6e}", s) for w, r, s in rows],
            )
        problems.extend(check_coverage(material, wavelengths, source, sources, rows))

        summary += [f"## {material.name} (`{material.id}`)", "", f"Density {material.density_kg_m3:g} kg/m^3. Composition: {material.composition_note}.", ""]
        summary += ["| Band | n, k | Reflectance |", "|---|---|---|"]
        for band, low, high, _ in BANDS:
            note = material.unknown_bands.get(band)
            reflectance = reflectance_in_band(rows, material.reflectance, low, high)
            summary.append(f"| {band} | {kinds_in_band(wavelengths, source, sources, low, high)} | {reflectance}{f' ({note})' if note else ''} |")
        summary += ["", f"0. {INTERPOLATED_CITATION}"]
        summary += [f"{index}. ({data.kind}) {data.citation}" for index, data in enumerate(sources, start=1)]
        summary += [f"r{index}. ({data.kind}) {data.citation}" for index, data in enumerate(material.reflectance, start=1)]
        summary.append("")

    (OUTPUT_DIR / "README.md").write_text("\n".join(summary))
    print(f"Wrote {(OUTPUT_DIR / 'README.md').relative_to(ROOT)}")
    if problems:
        raise SystemExit("Missing data:\n" + "\n".join(problems))


if __name__ == "__main__":
    main()
