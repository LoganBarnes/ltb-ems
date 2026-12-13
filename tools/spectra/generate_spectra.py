"""Writes the spectral tables the renderer loads (res/spectra/) and the expected values its
tests compare against (tests/data/).

Sources:
- CIE 1931 2 degree standard observer, CIE standard illuminants D65 and A, and the CIE
  fluorescent illuminants: CIE 015:2018 "Colorimetry, 4th edition", as distributed by
  colour-science (https://www.colour-science.org, BSD-3-Clause).
- ColorChecker reflectances: BabelColor average of 30 charts (Danny Pascale, BabelColor,
  "ColorChecker_RGB_and_spectra", 2012), as distributed by colour-science.
- Solar spectral irradiance: ASTM G173-03 reference spectra (derived from SMARTS 2.9.2), as
  distributed by pvlib-python (BSD-3-Clause). Download with `--download` or place
  `ASTMG173.csv` in `cache/`.

Run from this directory:  uv run python generate_spectra.py
"""

import argparse
import csv
import pathlib
import urllib.request
import warnings

import numpy as np

warnings.filterwarnings("ignore", module="colour")
import colour  # noqa: E402

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
SPECTRA_DIR = ROOT / "res" / "spectra"
TEST_DATA_DIR = ROOT / "tests" / "data"
CACHE_DIR = HERE / "cache"

G173_URL = "https://raw.githubusercontent.com/pvlib/pvlib-python/main/pvlib/data/ASTMG173.csv"

# The renderer's visible range (`ltb::ems::visible_grid`), sampled every nanometer.
VISIBLE_NM = np.arange(380.0, 781.0, 1.0)


def write_table(path, comments, header, columns):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as file:
        for line in comments:
            file.write(f"# {line}\n")
        writer = csv.writer(file)
        writer.writerow(header)
        for row in zip(*columns):
            writer.writerow([f"{value:.6g}" for value in row])
    print(f"Wrote {path.relative_to(ROOT)}")


def write_cmfs():
    cmfs = colour.MSDS_CMFS["CIE 1931 2 Degree Standard Observer"]
    write_table(
        SPECTRA_DIR / "cie_1931_2deg_cmf.csv",
        [
            "CIE 1931 2 degree standard observer color matching functions (dimensionless).",
            "Source: CIE 015:2018, via colour-science " + colour.__version__ + ".",
        ],
        ["wavelength_nm", "x_bar", "y_bar", "z_bar"],
        [cmfs.wavelengths, *cmfs.values.T],
    )


def write_illuminants():
    illuminants = {
        "d65": ("CIE standard illuminant D65 (average daylight)", "D65"),
        "a": ("CIE standard illuminant A (incandescent, 2856 K)", "A"),
        "fl2": ("CIE illuminant FL2 (cool white fluorescent)", "FL2"),
        "fl11": ("CIE illuminant FL11 (narrow band triphosphor fluorescent)", "FL11"),
    }
    for file_name, (description, key) in illuminants.items():
        sd = colour.SDS_ILLUMINANTS[key]
        write_table(
            SPECTRA_DIR / f"illuminant_{file_name}.csv",
            [
                description + ": relative spectral power (normalized to 100 at 560 nm).",
                "Source: CIE 015:2018, via colour-science " + colour.__version__ + ".",
            ],
            ["wavelength_nm", "relative_power"],
            [sd.wavelengths, sd.values],
        )


def read_g173(download):
    path = CACHE_DIR / "ASTMG173.csv"
    if not path.exists():
        if not download:
            raise SystemExit(f"Missing {path}: run with --download, or fetch {G173_URL} there")
        CACHE_DIR.mkdir(exist_ok=True)
        urllib.request.urlretrieve(G173_URL, path)
    rows = list(csv.reader(path.open()))
    data = np.array([[float(value) for value in row[:4]] for row in rows[2:]])
    return data[:, 0], data[:, 1], data[:, 2], data[:, 3]


def write_solar(download):
    wavelengths, extraterrestrial, global_tilt, direct = read_g173(download)
    write_table(
        SPECTRA_DIR / "astm_g173.csv",
        [
            "ASTM G173-03 reference solar spectral irradiance, W m^-2 nm^-1.",
            "extraterrestrial: top of atmosphere. global_tilt: hemispherical on a surface tilted",
            "37 degrees towards the equator. direct_circumsolar: direct normal plus the 2.5 degree",
            "circumsolar disk. Air mass 1.5 (sun 48.19 degrees from zenith).",
            "Source: ASTM G173-03 (SMARTS 2.9.2), via pvlib-python.",
        ],
        ["wavelength_nm", "extraterrestrial", "global_tilt", "direct_circumsolar"],
        [wavelengths, extraterrestrial, global_tilt, direct],
    )


def colorchecker():
    return colour.SDS_COLOURCHECKERS["BabelColor Average"]


def write_colorchecker():
    patches = colorchecker()
    names = list(patches.keys())
    wavelengths = patches[names[0]].wavelengths
    write_table(
        SPECTRA_DIR / "colorchecker_babelcolor.csv",
        [
            "ColorChecker Classic spectral reflectance (0 to 1), patches in chart order.",
            "Source: BabelColor average of 30 charts (D. Pascale, 2012), via colour-science "
            + colour.__version__ + ".",
        ],
        ["wavelength_nm", *[name.replace(" ", "_").lower() for name in names]],
        [wavelengths, *[patches[name].values for name in names]],
    )


def on_visible_grid(sd):
    """Linear interpolation onto VISIBLE_NM, as the renderer does."""
    return np.interp(VISIBLE_NM, sd.wavelengths, sd.values)


def write_expected_colorchecker_srgb():
    """Linear sRGB of each patch lit by D65, scaled so a perfect white reflector has Y = 1.

    Integrated as the renderer does: everything linearly interpolated every nanometer from 380
    to 780 nm. sRGB's white point is D65, so no chromatic adaptation is needed.
    """
    cmfs = colour.MSDS_CMFS["CIE 1931 2 Degree Standard Observer"]
    x_bar = np.interp(VISIBLE_NM, cmfs.wavelengths, cmfs.values[:, 0])
    y_bar = np.interp(VISIBLE_NM, cmfs.wavelengths, cmfs.values[:, 1])
    z_bar = np.interp(VISIBLE_NM, cmfs.wavelengths, cmfs.values[:, 2])
    d65 = on_visible_grid(colour.SDS_ILLUMINANTS["D65"])

    white_y = np.sum(d65 * y_bar)
    srgb = colour.RGB_COLOURSPACES["sRGB"]

    names, rows = [], []
    for name, sd in colorchecker().items():
        light = on_visible_grid(sd) * d65
        xyz = np.array([np.sum(light * x_bar), np.sum(light * y_bar), np.sum(light * z_bar)]) / white_y
        rows.append(srgb.matrix_XYZ_to_RGB @ xyz)
        names.append(name)

    path = TEST_DATA_DIR / "colorchecker_expected_srgb.csv"
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="") as file:
        file.write("# Linear sRGB of the BabelColor average ColorChecker patches lit by D65,\n")
        file.write("# scaled so a perfect white reflector has Y = 1 (colour-science "
                   + colour.__version__ + ").\n")
        writer = csv.writer(file)
        writer.writerow(["patch", "red", "green", "blue"])
        for name, rgb in zip(names, rows):
            writer.writerow([name.replace(" ", "_").lower(), *[f"{value:.6f}" for value in rgb]])
    print(f"Wrote {path.relative_to(ROOT)}")

    print("sRGB XYZ to RGB matrix (for color.glsl):")
    print(srgb.matrix_XYZ_to_RGB)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--download", action="store_true", help="Download missing source data")
    arguments = parser.parse_args()

    write_cmfs()
    write_illuminants()
    write_solar(arguments.download)
    write_colorchecker()
    write_expected_colorchecker_srgb()


if __name__ == "__main__":
    main()
