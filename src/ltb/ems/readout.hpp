// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/band.hpp"

// external
#include <glm/glm.hpp>

// standard
#include <optional>
#include <vector>

namespace ltb::ems
{

/// \brief How to show an image: `RenderSettings::exposure_ev100` and `black_level`.
struct DisplayRange
{
    float32   exposure_ev100 = 15.0F;
    glm::vec3 black_level    = { 0.0F, 0.0F, 0.0F };
};

/// \brief The exposure (EV100) at which the pixel at `percentile` of brightness, among the
///        pixels that aren't black, shows as white, from accumulated channels
///        (`Renderer::read_accumulation`). Brightness is luminance (Y) for CIE XYZ, else the
///        brightest channel. (Ignoring black pixels finds a small source in a dark scene, as
///        an X-ray tube.) Nothing if the image is black.
[[nodiscard( "Const computation" )]]
auto auto_exposure_ev100(
    std::vector< glm::vec3 > const& channels,
    bool                            cie_xyz,
    float32                         percentile = 0.99F
) -> std::optional< float32 >;

/// \brief A display range spanning the image, as a thermal camera's automatic gain: each
///        channel's `black_percentile` shows as black, and the exposure is
///        `auto_exposure_ev100` of what is left, but spans at least `min_span` of the black
///        level (so a scene at one temperature isn't stretched into noise; 10% is ~6 K in
///        thermal infrared at room temperature, where radiance changes 1.7% per kelvin).
///        Nothing if the image is black.
[[nodiscard( "Const computation" )]]
auto auto_display_range(
    std::vector< glm::vec3 > const& channels,
    float32                         black_percentile = 0.01F,
    float32                         min_span         = 0.1F
) -> std::optional< DisplayRange >;

/// \brief Where a bright source is in the image (pixel coordinates, x right and y down,
///        pixel centers at .5), by centroid localization: the average position of the pixels
///        brighter than half of the brightest (its 99.9th percentile, so a few noisy pixels
///        don't count), weighted by how much brighter. Nothing if nothing stands out (those
///        pixels cover more than `max_area` of the image) or the image is black. Brightness
///        is the brightest channel.
[[nodiscard( "Const computation" )]]
auto find_source(
    std::vector< glm::vec3 > const& channels,
    glm::uvec2                      size,
    float32                         max_area = 0.2F
) -> std::optional< glm::vec2 >;

/// \brief The power a single-mode receiver (one antenna, one polarization) with the same
///        gain in every direction would pick up in `band`, W, from each pixel's estimate of
///        the radiance averaged over all directions (`Renderer::read_surroundings`): half of
///        lambda^2 times that average, summed over the channels. Such an antenna's effective
///        area is lambda^2 / (4 pi) (from the antenna theorem: effective area integrated over
///        the sphere is lambda^2; Kraus, Antennas, 2.21), and it sees one of the two
///        polarizations. A receiver much smaller than the wavelength (the visor's sensor in
///        radio) is close to that: it hears what's behind it too.
[[nodiscard( "Const computation" )]]
auto received_power_w( std::vector< glm::vec3 > const& channels, Band const& band ) -> float32;

/// \brief `power_w` in dBm (decibels relative to 1 mW).
[[nodiscard( "Const computation" )]]
auto to_dbm( float32 power_w ) -> float32;

} // namespace ltb::ems
