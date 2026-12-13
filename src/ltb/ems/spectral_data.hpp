// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/spectrum.hpp"

// standard
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace ltb::ems
{

struct NamedSpectrum
{
    std::string name     = { };
    Spectrum    spectrum = { };
};

/// \brief Reads spectra from CSV text: `#` comment lines, a header whose first column is
///        `wavelength_nm` and whose other columns name the spectra, then one row of numbers
///        per wavelength. `source` names the text in errors (e.g. its file).
auto parse_spectra_csv( std::string_view text, std::string_view source )
    -> utils::Result< std::vector< NamedSpectrum > >;

/// \brief `parse_spectra_csv` on a file's contents.
auto read_spectra_csv( std::filesystem::path const& file )
    -> utils::Result< std::vector< NamedSpectrum > >;

/// \brief The spectrum called `name`.
auto find_spectrum( std::vector< NamedSpectrum > const& spectra, std::string_view name )
    -> utils::Result< Spectrum >;

/// \brief The CIE 1931 2 degree standard observer (dimensionless).
struct ColorMatchingFunctions
{
    Spectrum x_bar = { };
    Spectrum y_bar = { };
    Spectrum z_bar = { };
};

/// \brief A complex refractive index n + ik over wavelength.
struct ComplexIor
{
    Spectrum n = { };
    Spectrum k = { };
};

/// \brief Reference spectra the renderer and its tests use, generated into `res/spectra` by
///        `tools/spectra/generate_spectra.py` (whose header lists the sources).
struct StandardSpectra
{
    ColorMatchingFunctions cie_1931;

    /// \brief CIE illuminants, relative spectral power (100 at 560 nm).
    Spectrum illuminant_d65;
    Spectrum illuminant_a;
    Spectrum illuminant_fl2;
    Spectrum illuminant_fl11;

    /// \brief ASTM G173-03 direct normal plus circumsolar irradiance (sun 48.19 degrees from
    ///        zenith), W m^-2 nm^-1.
    Spectrum solar_direct_w_m2_nm;

    /// \brief ASTM G173-03 global irradiance on a surface tilted 37 degrees towards the sun's
    ///        side of the sky, W m^-2 nm^-1.
    Spectrum solar_global_tilt_w_m2_nm;

    /// \brief The BabelColor average ColorChecker reflectances (0 to 1), in chart order.
    std::vector< NamedSpectrum > colorchecker;

    /// \brief Measured optical constants of metals at room temperature.
    ComplexIor gold;
    ComplexIor silver;
    ComplexIor aluminum;
};

/// \brief Loads the standard spectra from `directory`.
auto load_standard_spectra( std::filesystem::path const& directory )
    -> utils::Result< StandardSpectra >;

/// \brief `load_standard_spectra` from this project's `res/spectra`.
auto load_standard_spectra( ) -> utils::Result< StandardSpectra >;

} // namespace ltb::ems
