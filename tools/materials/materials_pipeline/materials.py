"""The materials of the first scene and where each one's data comes from.

Each material lists its sources in priority order: at every wavelength the first one that
covers it is used. X-ray wavelengths (below 30 nm) always come from the composition. Bands a
material has no data for are listed in `unknown_bands` with the reason.
"""

from dataclasses import dataclass, field

from . import models, physics
from .sources import MEASURED, PROXY, Data, gabriel, itu_p2040, nist_compositions, refractiveindex, usgs_reflectance

# CRC Handbook of Chemistry and Physics, "Electrical Resistivity of Pure Metals", at 293 K.
CRC_RESISTIVITY = "resistivity at 293 K, CRC Handbook of Chemistry and Physics, 'Electrical Resistivity of Pure Metals'"

# The ColorChecker's "light skin" patch was made to match the reflectance of light skin.
COLORCHECKER_SKIN = "light_skin"

SEGELSTEIN = "main/H2O/nk/Segelstein.yml"


@dataclass
class Material:
    id: str
    name: str
    density_kg_m3: float
    fractions: dict
    composition_note: str
    optical: list = field(default_factory=list)
    reflectance: list = field(default_factory=list)
    unknown_bands: dict = field(default_factory=dict)


def _nist(name):
    density, fractions = nist_compositions()[name]
    return density, fractions, f"NIST Table 2, '{name}' ({_format_fractions(fractions)})"


def _format_fractions(fractions):
    return ", ".join(f"{physics.SYMBOLS[z]} {w:.4f}" for z, w in sorted(fractions.items()))


def _formula(atoms, label):
    fractions = physics.mass_fractions_from_formula(atoms)
    return fractions, f"{label} ({_format_fractions(fractions)})"


def _graybody(emissivity, reason):
    return models.graybody_reflectance(emissivity, 3e-6, 1e-3, reason)


NONMETAL_GRAYBODY = (
    "typical of nonmetallic building materials in the thermal infrared (0.85-0.95); no measured "
    "spectrum yet (the ECOSTRESS library has some, behind a download form)"
)


def scene_materials(colorchecker_light_skin):
    """The materials of the first scene. `colorchecker_light_skin` is Data for the skin proxy."""
    materials = []

    # Metals ----------------------------------------------------------------------------------
    materials.append(
        Material(
            id="aluminum",
            name="Aluminum",
            density_kg_m3=2699.0,
            fractions={13: 1.0},
            composition_note="Al",
            optical=[
                refractiveindex("main/Al/nk/Rakic.yml"),
                models.good_conductor(1.0 / 2.65e-8, 200e-6, CRC_RESISTIVITY),
            ],
        )
    )
    materials.append(
        Material(
            id="copper",
            name="Copper",
            density_kg_m3=8960.0,
            fractions={29: 1.0},
            composition_note="Cu",
            optical=[
                refractiveindex("main/Cu/nk/Johnson.yml"),
                refractiveindex("main/Cu/nk/Hagemann.yml"),
                models.good_conductor(1.0 / 1.678e-8, 248e-6, CRC_RESISTIVITY),
            ],
        )
    )
    iron_note = "; pure iron standing in for steel"
    materials.append(
        Material(
            id="steel",
            name="Steel (iron data)",
            density_kg_m3=7874.0,
            fractions={26: 1.0},
            composition_note="Fe (pure iron for carbon steel)",
            optical=[
                refractiveindex("main/Fe/nk/Johnson.yml", PROXY, iron_note),
                refractiveindex("main/Fe/nk/Werner.yml", PROXY, iron_note),
                refractiveindex("main/Fe/nk/Ordal.yml", PROXY, iron_note),
                models.good_conductor(1.0 / 9.61e-8, 286e-6, CRC_RESISTIVITY + iron_note),
            ],
        )
    )
    materials.append(
        Material(
            id="lead",
            name="Lead",
            density_kg_m3=11350.0,
            fractions={82: 1.0},
            composition_note="Pb",
            optical=[
                refractiveindex("main/Pb/nk/Mathewson-298K.yml"),
                refractiveindex("main/Pb/nk/Werner.yml"),
                refractiveindex("main/Pb/nk/Ordal.yml"),
                models.good_conductor(1.0 / 20.8e-8, 667e-6, CRC_RESISTIVITY),
            ],
        )
    )

    # Glass and water -------------------------------------------------------------------------
    soda_lime = physics.combine_fractions(
        [
            (0.73, physics.mass_fractions_from_formula({14: 1, 8: 2})),  # SiO2
            (0.14, physics.mass_fractions_from_formula({11: 2, 8: 1})),  # Na2O
            (0.09, physics.mass_fractions_from_formula({20: 1, 8: 1})),  # CaO
            (0.04, physics.mass_fractions_from_formula({12: 1, 8: 1})),  # MgO
        ]
    )
    silica_note = "; fused silica standing in for soda-lime glass"
    materials.append(
        Material(
            id="window_glass",
            name="Window glass (soda-lime)",
            density_kg_m3=2500.0,
            fractions=soda_lime,
            composition_note=f"assumed typical soda-lime glass, 73% SiO2, 14% Na2O, 9% CaO, 4% MgO by mass ({_format_fractions(soda_lime)})",
            optical=[
                refractiveindex("glass/misc/soda-lime/nk/Rubin-clear.yml"),
                refractiveindex("glass/misc/soda-lime/nk/Rubin-IR.yml"),
                refractiveindex("main/SiO2/nk/Franta.yml", PROXY, silica_note),
                itu_p2040("Glass", extrapolate_below_ghz=0.03),
            ],
        )
    )
    water_fractions, water_note = _formula({1: 2, 8: 1}, "H2O")
    materials.append(
        Material(
            id="water",
            name="Water",
            density_kg_m3=998.0,
            fractions=water_fractions,
            composition_note=water_note,
            optical=[refractiveindex(SEGELSTEIN)],
        )
    )

    # Building materials (diffuse in the optical bands) ---------------------------------------
    gypsum, gypsum_note = _formula({20: 1, 16: 1, 8: 6, 1: 4}, "gypsum, CaSO4 2H2O")
    materials.append(
        Material(
            id="drywall",
            name="Drywall (gypsum board)",
            density_kg_m3=700.0,
            fractions=gypsum,
            composition_note=f"{gypsum_note}; assumed board density 700 kg/m^3 (typically 600-800)",
            optical=[itu_p2040("Plasterboard", extrapolate_below_ghz=0.03)],
            reflectance=[
                usgs_reflectance("Gypsum_SU2202_BECKa_AREF", "; gypsum powder standing in for unpainted board"),
                _graybody(0.9, NONMETAL_GRAYBODY),
            ],
        )
    )
    density, fractions, note = _nist("Concrete, Ordinary")
    materials.append(
        Material(
            id="concrete",
            name="Concrete",
            density_kg_m3=density,
            fractions=fractions,
            composition_note=note,
            optical=[itu_p2040("Concrete", extrapolate_below_ghz=0.03)],
            reflectance=[usgs_reflectance("Concrete_GDS375_Lt_Gry_Road_ASDFRa_AREF"), _graybody(0.9, NONMETAL_GRAYBODY)],
        )
    )
    wood = {6: 0.50, 1: 0.06, 8: 0.44}
    cellulose_note = "; cellulose standing in for wood"
    materials.append(
        Material(
            id="wood",
            name="Wood (pine)",
            density_kg_m3=500.0,
            fractions=wood,
            composition_note=f"assumed dry wood, 50% C, 6% H, 44% O by mass; density 500 kg/m^3",
            optical=[
                refractiveindex("organic/(C6H10O5)n - cellulose/nk/Sultanova.yml", PROXY, cellulose_note),
                itu_p2040("Wood"),
            ],
            reflectance=[usgs_reflectance("Wood_Beam_GDS363_Nw_Pine_2X4_ASDFRa_AREF"), _graybody(0.9, NONMETAL_GRAYBODY)],
        )
    )
    density, fractions, note = _nist("Polyvinyl Chloride")
    pvc_note = "; pure PVC standing in for vinyl tile"
    materials.append(
        Material(
            id="vinyl_tile",
            name="Vinyl floor tile",
            density_kg_m3=density,
            fractions=fractions,
            composition_note=f"{note}; real tiles also contain mineral filler",
            optical=[
                refractiveindex("organic/(C2H3Cl)n - polyvinyl chloride/nk/Zhang.yml", PROXY, pvc_note),
                itu_p2040("Vinyl tile", extrapolate_below_ghz=0.03),
            ],
            reflectance=[usgs_reflectance("Plastic_Vinyl_GDS372_White_ASDFRa_AREF")],
        )
    )
    density, fractions, note = _nist("Polyethylene")
    materials.append(
        Material(
            id="polyethylene",
            name="Plastic (polyethylene)",
            density_kg_m3=density,
            fractions=fractions,
            composition_note=note,
            optical=[
                refractiveindex("organic/(C2H4)n - polyethylene/nk/David.yml"),
                refractiveindex("organic/(C2H4)n - polyethylene/nk/Smith.yml"),
                models.constant_dielectric(
                    2.3, 2e-4, 1e-3, 100.0, "approximate values for polyethylene, A. R. von Hippel, Dielectric Materials and Applications (1954)"
                ),
            ],
            # Opaque white plastic: the measured film n, k stops at 12 um, so the thermal band
            # uses a graybody like the other nonmetals.
            reflectance=[usgs_reflectance("Plastic_HDPE_GDS384_Wht_Opaq_ASDFRa_AREF"), _graybody(0.9, NONMETAL_GRAYBODY)],
        )
    )
    cellulose, cellulose_formula = _formula({6: 6, 1: 10, 8: 5}, "cellulose, C6H10O5")
    materials.append(
        Material(
            id="cotton",
            name="Cotton fabric",
            density_kg_m3=400.0,
            fractions=cellulose,
            composition_note=f"{cellulose_formula}; assumed fabric density 400 kg/m^3 (fiber 1540, mostly air)",
            optical=[
                refractiveindex("organic/(C6H10O5)n - cellulose/nk/Sultanova.yml"),
                itu_p2040("Ceiling board", extrapolate_below_ghz=0.03, kind=PROXY, note="; low-density fibrous board standing in for fabric"),
            ],
            reflectance=[usgs_reflectance("Cotton_Fabric_GDS437_White_ASDFRa_AREF"), _graybody(0.9, NONMETAL_GRAYBODY)],
        )
    )

    # Human tissue ----------------------------------------------------------------------------
    water_note = "; water standing in for tissue (65-80% water)"
    density, fractions, note = _nist("Tissue, Soft (ICRU-44)")
    materials.append(
        Material(
            id="skin",
            name="Skin",
            density_kg_m3=density,
            fractions=fractions,
            composition_note=f"{note}, standing in for skin",
            optical=[refractiveindex(SEGELSTEIN, PROXY, water_note).clipped(30e-9, 100e-6), gabriel("Skin dry")],
            reflectance=[colorchecker_light_skin],
        )
    )
    density, fractions, note = _nist("Muscle, Skeletal (ICRU-44)")
    materials.append(
        Material(
            id="muscle",
            name="Muscle",
            density_kg_m3=density,
            fractions=fractions,
            composition_note=note,
            optical=[refractiveindex(SEGELSTEIN, PROXY, water_note).clipped(30e-9, 100e-6), gabriel("Muscle")],
        )
    )
    density, fractions, note = _nist("Bone, Cortical (ICRU-44)")
    materials.append(
        Material(
            id="bone",
            name="Bone (cortical)",
            density_kg_m3=density,
            fractions=fractions,
            composition_note=note,
            optical=[gabriel("Bone cortical")],
            unknown_bands={
                "ultraviolet": "inside the body, never seen in the optical bands",
                "visible": "inside the body, never seen in the optical bands",
                "near infrared": "inside the body, never seen in the optical bands",
                "thermal infrared": "inside the body, so it doesn't emit to the outside",
            },
        )
    )
    return materials
