// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/spectral_data.hpp"
#include "ltb/ems/spectrum.hpp"

// standard
#include <array>
#include <span>
#include <string_view>

namespace ltb::ems
{

/// \brief The bands of the spectrum the visor can show.
enum class BandId : uint32
{
    XRay,
    NearUltraviolet,
    Visible,
    NearInfrared,
    ThermalInfrared,
    Microwave,
    Radio,
};

/// \brief A range of wavelengths the visor senses and shows.
struct Band
{
    BandId           id           = BandId::Visible;
    std::string_view key          = { }; ///< For the command line, e.g. "thermal".
    std::string_view name         = { }; ///< For people, e.g. "Thermal infrared".
    std::string_view library_band = { }; ///< The band's name in the material files.
    float32          first_nm     = 0.0F;
    float32          last_nm      = 0.0F;

    /// \brief Whether the band is sampled evenly in log wavelength (wide bands) rather than
    ///        in wavelength.
    bool logarithmic = false;

    /// \brief What the band shows, for the GUI.
    std::string_view description = { };
};

/// \brief Every band, from the shortest wavelengths to the longest.
[[nodiscard( "Const computation" )]]
auto bands( ) -> std::span< Band const >;

[[nodiscard( "Const computation" )]]
auto band( BandId id ) -> Band const&;

/// \brief The band whose key is `key` (e.g. "xray", "visible", "radio").
auto find_band( std::string_view key ) -> utils::Result< Band >;

/// \brief How many wavelengths every band is tabulated at. Must match `spectra.glsl`.
inline constexpr auto band_sample_count = 401U;

/// \brief The wavelengths the renderer tabulates `band`'s spectra at.
[[nodiscard( "Const computation" )]]
auto band_grid( Band const& band ) -> SpectralGrid;

/// \brief The middle of the band (the geometric mean of its ends), in nm.
[[nodiscard( "Const computation" )]]
auto center_wavelength_nm( Band const& band ) -> float32;

/// \brief What the visor's sensor records in a band: three channels, each the integral of
///        spectral radiance times a response curve.
struct Sensor
{
    SpectralGrid grid = visible_grid;

    /// \brief Response (0 to 1) at each wavelength. For visible light the CIE 1931 color
    ///        matching functions (X, Y, Z); otherwise the band split into three overlapping
    ///        sub-bands shown as false color, red for the longest wavelengths and blue for
    ///        the shortest, as in satellite imagery.
    std::array< Spectrum, 3 > channels = { };

    /// \brief Whether the channels are CIE XYZ (shown through the XYZ to sRGB matrix), not
    ///        false color.
    bool cie_xyz = false;

    /// \brief Multiplies the channels: 683 lm/W for visible light, so they come out in
    ///        cd m^-2; 1 for the other bands (W m^-2 sr^-1).
    float32 display_scale = 1.0F;
};

/// \brief The visible sensor: CIE 1931 XYZ in cd m^-2.
[[nodiscard( "Const computation" )]]
auto visible_sensor( ColorMatchingFunctions const& cmfs ) -> Sensor;

/// \brief The sensor for `band` (`cmfs` only matter for visible light).
[[nodiscard( "Const computation" )]]
auto band_sensor( Band const& band, ColorMatchingFunctions const& cmfs ) -> Sensor;

/// \brief The default width of the visor's sensor, which sets how sharp each band can be:
///        a face-sized aperture.
inline constexpr auto default_aperture_m = 0.3F;

} // namespace ltb::ems
