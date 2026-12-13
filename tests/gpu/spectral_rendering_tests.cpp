// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////

// Checks the spectral path tracer against answers known without it: energy conservation
// (a white furnace) and the colors of the ColorChecker computed independently by
// colour-science (`tools/spectra/generate_spectra.py`).

// project
#include "ray_tracing_gpu_fixture.hpp"
#include "ltb/ems/lighting.hpp"
#include "ltb/ems/optics.hpp"
#include "ltb/ems/renderer.hpp"
#include "ltb/ems/test_scene.hpp"

// external
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

// standard
#include <array>
#include <cmath>
#include <fstream>
#include <numbers>
#include <string>

namespace ltb::ems
{
namespace
{

/// \brief Decodes an 8-bit sRGB value to linear.
auto srgb_to_linear( uint8 const encoded ) -> float32
{
    auto const value = static_cast< float32 >( encoded ) / 255.0F;
    return value <= 0.04045F ? value / 12.92F : std::pow( ( value + 0.055F ) / 1.055F, 2.4F );
}

/// \brief The average linear sRGB of the pixels within `radius` of `center`.
auto average_linear(
    std::vector< uint8 > const& pixels,
    glm::uvec2 const            size,
    glm::ivec2 const            center,
    int32 const                 radius
) -> glm::vec3
{
    auto sum   = glm::vec3( 0.0F );
    auto count = 0.0F;
    for ( auto y = center.y - radius; y <= center.y + radius; ++y )
    {
        for ( auto x = center.x - radius; x <= center.x + radius; ++x )
        {
            auto const index
                = ( ( static_cast< size_t >( y ) * size.x ) + static_cast< size_t >( x ) ) * 4UZ;
            sum += glm::vec3(
                srgb_to_linear( pixels[ index ] ),
                srgb_to_linear( pixels[ index + 1UZ ] ),
                srgb_to_linear( pixels[ index + 2UZ ] )
            );
            count += 1.0F;
        }
    }
    return sum / count;
}

/// \brief The exposure at which `luminance_cd_m2` shows as `display_value`.
auto exposure_for( float32 const luminance_cd_m2, float32 const display_value ) -> float32
{
    return std::log2( luminance_cd_m2 / ( 1.2F * display_value ) );
}

/// \brief Which of the renderer's accumulated averages to read.
enum class Accumulated : uint8
{
    Image,
    Surroundings,
};

class SpectralRenderingTest : public RayTracingGpuTest
{
protected:
    void SetUp( ) override
    {
        RayTracingGpuTest::SetUp( );
        if ( IsSkipped( ) || HasFatalFailure( ) )
        {
            return;
        }
        auto spectra = load_standard_spectra( );
        ASSERT_TRUE( spectra.has_value( ) ) << spectra.error( ).error_message( );
        spectra_.emplace( std::move( spectra.value( ) ) );
    }

    auto spectra( ) const -> StandardSpectra const&
    {
        return spectra_.value( );
    }

    auto render(
        Scene const&          scene,
        RenderSettings const& settings,
        glm::uvec2 const      size,
        uint32 const          samples
    ) -> std::vector< uint8 >
    {
        auto renderer = Renderer::create(
            gpu( ),
            command_pool( ),
            queue( ),
            scene,
            visible_sensor( spectra_->cie_1931 ),
            size
        );
        EXPECT_TRUE( renderer.has_value( ) ) << renderer.error( ).error_message( );
        if ( !renderer )
        {
            return { };
        }
        auto pixels
            = renderer
                  ->render_and_read_pixels( gpu( ), command_pool( ), queue( ), settings, samples );
        EXPECT_TRUE( pixels.has_value( ) ) << pixels.error( ).error_message( );
        return pixels.value_or( std::vector< uint8 >{ } );
    }

    /// \brief The accumulated sensor channels (before exposure) of `samples` samples: the
    ///        image's, or the averages over all directions (`Renderer::read_surroundings`).
    auto render_channels(
        Scene const&          scene,
        Sensor const&         sensor,
        RenderSettings const& settings,
        glm::uvec2 const      size,
        uint32 const          samples,
        Accumulated const     accumulated = Accumulated::Image
    ) -> std::vector< glm::vec3 >
    {
        auto renderer = Renderer::create( gpu( ), command_pool( ), queue( ), scene, sensor, size );
        EXPECT_TRUE( renderer.has_value( ) ) << renderer.error( ).error_message( );
        if ( !renderer )
        {
            return { };
        }
        auto pixels
            = renderer
                  ->render_and_read_pixels( gpu( ), command_pool( ), queue( ), settings, samples );
        EXPECT_TRUE( pixels.has_value( ) ) << pixels.error( ).error_message( );
        auto channels = ( accumulated == Accumulated::Image )
                          ? renderer->read_accumulation( gpu( ), command_pool( ), queue( ) )
                          : renderer->read_surroundings( gpu( ), command_pool( ), queue( ) );
        EXPECT_TRUE( channels.has_value( ) ) << channels.error( ).error_message( );
        return channels.value_or( std::vector< glm::vec3 >{ } );
    }

private:
    std::optional< StandardSpectra > spectra_ = std::nullopt;
};

/// \brief The average of `channels` over the square of pixels `radius` around `center`.
auto average_channels(
    std::vector< glm::vec3 > const& channels,
    glm::uvec2 const                size,
    glm::ivec2 const                center,
    int32 const                     radius
) -> glm::vec3
{
    auto sum   = glm::vec3{ 0.0F };
    auto count = 0.0F;
    for ( auto y = center.y - radius; y <= center.y + radius; ++y )
    {
        for ( auto x = center.x - radius; x <= center.x + radius; ++x )
        {
            sum += channels[ ( static_cast< size_t >( y ) * size.x ) + static_cast< size_t >( x ) ];
            count += 1.0F;
        }
    }
    return sum / count;
}

/// \brief A unit box of `material` in a uniform sky, at the origin.
auto furnace_scene( Material material, Lighting lighting ) -> Scene
{
    return {
        .meshes    = { unit_box_mesh( ) },
        .materials = { std::move( material ) },
        .instances = { { .mesh = 0U, .material = 0U } },
        .lighting  = std::move( lighting ),
    };
}

/// \brief A unit box with the given albedo in a uniform sky.
auto furnace_scene( Spectrum const& albedo, Lighting lighting ) -> Scene
{
    return furnace_scene( Material{ .name = "furnace", .albedo = albedo }, std::move( lighting ) );
}

/// \brief Looking at the furnace box face-on from 4 m, with sky all around it, at an exposure
///        that shows `sky_luminance` as `sky_display`.
auto furnace_settings( float32 const sky_luminance, float32 const sky_display ) -> RenderSettings
{
    return {
        .view           = { .eye = { 0.0F, -4.0F, 0.0F }, .look_at = { 0.0F, 0.0F, 0.0F } },
        .exposure_ev100 = exposure_for( sky_luminance, sky_display ),
    };
}

/// \brief The linear sRGB display value of spectral radiance `radiance` at `ev100`,
///        computed on the CPU.
auto expected_display(
    Spectrum const&               radiance,
    ColorMatchingFunctions const& cmfs,
    float32 const                 ev100
) -> glm::vec3
{
    auto const xyz = luminous_efficacy_lm_w
                   * glm::vec3(
                         integrate_product( radiance, cmfs.x_bar, visible_grid ),
                         integrate_product( radiance, cmfs.y_bar, visible_grid ),
                         integrate_product( radiance, cmfs.z_bar, visible_grid )
                   );
    // IEC 61966-2-1, as rows.
    auto const linear = glm::vec3(
        glm::dot( glm::vec3( 3.2406F, -1.5372F, -0.4986F ), xyz ),
        glm::dot( glm::vec3( -0.9689F, 1.8758F, 0.0415F ), xyz ),
        glm::dot( glm::vec3( 0.0557F, -0.2040F, 1.0570F ), xyz )
    );
    return linear * exposure_scale( ev100 );
}

TEST_F( SpectralRenderingTest, WhiteFurnaceConservesEnergy )
{
    constexpr auto size        = glm::uvec2{ 32U, 32U };
    constexpr auto sky_display = 0.5F;
    auto const     sky = uniform_sky( constant_spectrum( 1.0F ), spectra( ).cie_1931, 100.0F );

    auto const settings = RenderSettings{
        .view           = { .eye = { 0.0F, -4.0F, 0.0F }, .look_at = { 0.0F, 0.0F, 0.0F } },
        .exposure_ev100 = exposure_for( 100.0F, sky_display ),
    };

    auto const center = glm::ivec2( size / 2U );
    auto const corner = glm::ivec2( 2, 2 );

    // A white box (albedo 1, convex, so every bounce leaves for the sky) looks exactly like
    // the sky behind it.
    auto const white
        = render( furnace_scene( constant_spectrum( 1.0F ), sky ), settings, size, 1024U );
    ASSERT_FALSE( white.empty( ) );
    auto const white_box = average_linear( white, size, center, 2 );
    auto const white_sky = average_linear( white, size, corner, 1 );
    EXPECT_NEAR( white_box.r, white_sky.r, 0.01F );
    EXPECT_NEAR( white_box.g, white_sky.g, 0.01F );
    EXPECT_NEAR( white_box.b, white_sky.b, 0.01F );

    // An equal-energy sky has Y = 0.5 at this exposure.
    auto const sky_y
        = ( 0.2126F * white_sky.r ) + ( 0.7152F * white_sky.g ) + ( 0.0722F * white_sky.b );
    EXPECT_NEAR( sky_y, sky_display, 0.01F );

    // Half the albedo, half the light.
    auto const grey
        = render( furnace_scene( constant_spectrum( 0.5F ), sky ), settings, size, 1024U );
    ASSERT_FALSE( grey.empty( ) );
    auto const grey_box = average_linear( grey, size, center, 2 );
    EXPECT_NEAR( grey_box.g / white_sky.g, 0.5F, 0.01F );
}

TEST_F( SpectralRenderingTest, ClearGlassConservesEnergy )
{
    constexpr auto size   = glm::uvec2{ 32U, 32U };
    auto const     sky    = uniform_sky( constant_spectrum( 1.0F ), spectra( ).cie_1931, 100.0F );
    auto const     center = glm::ivec2( size / 2U );

    // Every path through or off non-absorbing glass ends in the sky, so a smooth glass box
    // looks exactly like the sky.
    auto glass = Material{
        .name    = "glass",
        .surface = Surface::Dielectric,
        .ior_n   = constant_spectrum( 1.5F )
    };
    auto const smooth
        = render( furnace_scene( glass, sky ), furnace_settings( 100.0F, 0.5F ), size, 1024U );
    ASSERT_FALSE( smooth.empty( ) );
    auto const smooth_box = average_linear( smooth, size, center, 2 );
    auto const smooth_sky = average_linear( smooth, size, { 2, 2 }, 1 );
    EXPECT_NEAR( smooth_box.g / smooth_sky.g, 1.0F, 0.01F );

    // Rough microfacets lose some light (paths that would scatter between microfacets end),
    // but never gain any. Inside the box the light meets the surface many times, so the loss
    // adds up: about 2% at this roughness, 14% at 0.3 and 32% at 0.5.
    glass.roughness = 0.1F;
    auto const rough
        = render( furnace_scene( glass, sky ), furnace_settings( 100.0F, 0.5F ), size, 1024U );
    ASSERT_FALSE( rough.empty( ) );
    auto const rough_ratio = average_linear( rough, size, center, 2 ).g / smooth_sky.g;
    EXPECT_GT( rough_ratio, 0.95F );
    EXPECT_LT( rough_ratio, 1.01F );
}

TEST_F( SpectralRenderingTest, SmoothGoldReflectsItsFresnelReflectance )
{
    constexpr auto size = glm::uvec2{ 32U, 32U };
    auto const&    cmfs = spectra( ).cie_1931;
    auto const     sky  = uniform_sky( constant_spectrum( 1.0F ), cmfs, 100.0F );

    auto const gold = Material{
        .name    = "gold",
        .surface = Surface::Conductor,
        .ior_n   = spectra( ).gold.n,
        .ior_k   = spectra( ).gold.k,
    };
    auto const settings = furnace_settings( 100.0F, 0.5F );
    auto const pixels   = render( furnace_scene( gold, sky ), settings, size, 1024U );
    ASSERT_FALSE( pixels.empty( ) );

    // Face-on, the box reflects the sky behind the camera at normal incidence.
    auto reflected = Spectrum{ };
    for ( auto index = 0U; index < visible_grid.count; ++index )
    {
        auto const wavelength
            = visible_grid.first_nm + ( static_cast< float32 >( index ) * visible_grid.step_nm );
        reflected.wavelengths_nm.push_back( wavelength );
        reflected.values.push_back(
            evaluate( sky.sky_radiance_w_m2_sr_nm, wavelength )
            * fresnel_conductor(
                1.0F,
                evaluate( gold.ior_n, wavelength ),
                evaluate( gold.ior_k, wavelength )
            )
        );
    }

    auto const expected
        = glm::clamp( expected_display( reflected, cmfs, settings.exposure_ev100 ), 0.0F, 1.0F );
    auto const rendered = average_linear( pixels, size, glm::ivec2( size / 2U ), 2 );
    EXPECT_NEAR( rendered.r, expected.r, 0.02F * expected.r + 0.004F );
    EXPECT_NEAR( rendered.g, expected.g, 0.02F * expected.g + 0.004F );
    EXPECT_NEAR( rendered.b, expected.b, 0.02F * expected.b + 0.004F );

    // Gold: much more red than blue.
    EXPECT_GT( rendered.r, 2.0F * rendered.b );
}

TEST_F( SpectralRenderingTest, AbsorptionFollowsBeerLambert )
{
    constexpr auto size             = glm::uvec2{ 32U, 32U };
    constexpr auto absorption_per_m = 2.0F;
    auto const     sky = uniform_sky( constant_spectrum( 1.0F ), spectra( ).cie_1931, 100.0F );

    // A refractive index of 1 neither reflects nor bends light, so the box only absorbs: the
    // sky seen through its 1 m depth is dimmed by exp(-2).
    auto const absorber = Material{
        .name             = "absorber",
        .surface          = Surface::Dielectric,
        .ior_n            = constant_spectrum( 1.0F ),
        .absorption_per_m = constant_spectrum( absorption_per_m ),
    };
    auto const pixels
        = render( furnace_scene( absorber, sky ), furnace_settings( 100.0F, 0.5F ), size, 256U );
    ASSERT_FALSE( pixels.empty( ) );

    auto const box    = average_linear( pixels, size, glm::ivec2( size / 2U ), 2 );
    auto const behind = average_linear( pixels, size, { 2, 2 }, 1 );
    EXPECT_NEAR( box.g / behind.g, std::exp( -absorption_per_m ), 0.01F );
}

TEST_F( SpectralRenderingTest, EmittersShowTheirLuminance )
{
    // A black box that glows like a fluorescent tube (CIE FL2), in a black sky.
    constexpr auto size      = glm::uvec2{ 32U, 32U };
    constexpr auto luminance = 5000.0F;
    auto const&    cmfs      = spectra( ).cie_1931;
    auto const     emission = radiance_with_luminance( spectra( ).illuminant_fl2, cmfs, luminance );

    auto const lamp = Material{
        .name                = "lamp",
        .albedo              = constant_spectrum( 0.0F ),
        .emission_w_m2_sr_nm = emission
    };
    auto const settings = furnace_settings( luminance, 0.5F );
    auto const pixels   = render(
        furnace_scene( lamp, Lighting{ .sky_radiance_w_m2_sr_nm = constant_spectrum( 0.0F ) } ),
        settings,
        size,
        1024U
    );
    ASSERT_FALSE( pixels.empty( ) );

    auto const expected
        = glm::clamp( expected_display( emission, cmfs, settings.exposure_ev100 ), 0.0F, 1.0F );
    auto const rendered = average_linear( pixels, size, glm::ivec2( size / 2U ), 2 );
    EXPECT_NEAR( rendered.r, expected.r, 0.02F * expected.r + 0.004F );
    EXPECT_NEAR( rendered.g, expected.g, 0.02F * expected.g + 0.004F );
    EXPECT_NEAR( rendered.b, expected.b, 0.02F * expected.b + 0.004F );

    auto const luma
        = ( 0.2126F * rendered.r ) + ( 0.7152F * rendered.g ) + ( 0.0722F * rendered.b );
    EXPECT_NEAR( luma, 0.5F, 0.01F );
    EXPECT_EQ( average_linear( pixels, size, { 2, 2 }, 1 ), glm::vec3( 0.0F ) );
}

struct ExpectedPatch
{
    std::string name;
    glm::vec3   linear_srgb;
};

auto read_expected_patches( ) -> std::vector< ExpectedPatch >
{
    auto stream
        = std::ifstream{ std::string{ LTB_EMS_TEST_DATA_DIR } + "/colorchecker_expected_srgb.csv" };
    auto patches = std::vector< ExpectedPatch >{ };
    auto line    = std::string{ };
    while ( std::getline( stream, line ) )
    {
        if ( line.empty( ) || line.starts_with( '#' ) || line.starts_with( "patch" ) )
        {
            continue;
        }
        auto fields = std::vector< std::string >{ };
        auto field  = std::string{ };
        auto input  = std::istringstream{ line };
        while ( std::getline( input, field, ',' ) )
        {
            fields.push_back( field );
        }
        patches.push_back(
            { fields[ 0 ],
              { std::stof( fields[ 1 ] ), std::stof( fields[ 2 ] ), std::stof( fields[ 3 ] ) } }
        );
    }
    return patches;
}

TEST_F( SpectralRenderingTest, ColorCheckerUnderD65MatchesColourScience )
{
    auto const expected = read_expected_patches( );
    ASSERT_EQ( expected.size( ), 24U );
    ASSERT_EQ( spectra( ).colorchecker.size( ), 24U );

    // The chart's 24 patches as flat tiles in 6 columns and 4 rows, all with their tops at the
    // same height, so light reflected off a tile can only go to the sky: each tile shows its
    // reflectance times the sky. A perfect white reflector would show Y = 1.
    constexpr auto columns   = 6;
    constexpr auto rows      = 4;
    constexpr auto spacing   = 1.25F;
    constexpr auto luminance = 1000.0F;

    auto scene = Scene{
        .meshes   = { unit_box_mesh( ) },
        .lighting = uniform_sky( spectra( ).illuminant_d65, spectra( ).cie_1931, luminance )
    };
    for ( auto index = 0; index < columns * rows; ++index )
    {
        auto const column = static_cast< float32 >( index % columns );
        auto const row    = static_cast< float32 >( index / columns );
        auto const center
            = glm::vec3( ( column - 2.5F ) * spacing, ( 1.5F - row ) * spacing, 0.0F );

        scene.materials.push_back(
            { .name   = expected[ static_cast< size_t >( index ) ].name,
              .albedo = spectra( ).colorchecker[ static_cast< size_t >( index ) ].spectrum }
        );
        scene.instances.push_back( {
            .mesh              = 0U,
            .material          = static_cast< uint32 >( index ),
            .world_from_object = glm::
                scale( glm::translate( glm::mat4( 1.0F ), center ), glm::vec3( 1.0F, 1.0F, 0.1F ) ),
        } );
    }

    // Looking straight down from far away, so the view is close to orthographic.
    constexpr auto size        = glm::uvec2{ 120U, 80U };
    constexpr auto distance    = 40.0F;
    constexpr auto half_height = 2.7F;
    auto const     settings    = RenderSettings{
               .view = {
                   .eye      = { 0.0F, 0.0F, distance },
                   .look_at  = { 0.0F, 0.0F, 0.0F },
                   .vertical = { 0.0F, 1.0F, 0.0F },
                   .fov_y    = 2.0F * std::atan( half_height / distance ),
        },
               .exposure_ev100 = exposure_for( luminance, 1.0F ),
    };

    auto const pixels = render( scene, settings, size, 1024U );
    ASSERT_FALSE( pixels.empty( ) );

    // Where each tile's center lands in the image (the tiles' tops are 0.05 closer).
    auto const pixels_per_meter = ( static_cast< float32 >( size.y ) * 0.5F )
                                / ( half_height * ( distance - 0.05F ) / distance );
    for ( auto index = 0; index < columns * rows; ++index )
    {
        auto const column = static_cast< float32 >( index % columns );
        auto const row    = static_cast< float32 >( index / columns );
        auto const pixel  = glm::ivec2(
            static_cast< int32 >(
                ( static_cast< float32 >( size.x ) * 0.5F )
                + ( ( column - 2.5F ) * spacing * pixels_per_meter )
            ),
            static_cast< int32 >(
                ( static_cast< float32 >( size.y ) * 0.5F )
                - ( ( 1.5F - row ) * spacing * pixels_per_meter )
            )
        );

        auto const& patch    = expected[ static_cast< size_t >( index ) ];
        auto const  rendered = average_linear( pixels, size, pixel, 2 );
        auto const  target   = glm::clamp( patch.linear_srgb, 0.0F, 1.0F );
        auto const  allowed  = glm::max( glm::vec3( 0.006F ), target * 0.03F );

        EXPECT_NEAR( rendered.r, target.r, allowed.r ) << patch.name;
        EXPECT_NEAR( rendered.g, target.g, allowed.g ) << patch.name;
        EXPECT_NEAR( rendered.b, target.b, allowed.b ) << patch.name;
    }
}

/// \brief The average linear sRGB of row `y`'s lit pixels (any channel above `threshold`), and
///        how many there are.
auto lit_pixels_in_row(
    std::vector< uint8 > const& pixels,
    glm::uvec2 const            size,
    uint32 const                y,
    uint8 const                 threshold
) -> std::pair< glm::vec3, uint32 >
{
    auto sum   = glm::vec3( 0.0F );
    auto count = 0U;
    for ( auto x = 0U; x < size.x; ++x )
    {
        auto const index = ( ( static_cast< size_t >( y ) * size.x ) + x ) * 4UZ;
        if ( std::max( { pixels[ index ], pixels[ index + 1UZ ], pixels[ index + 2UZ ] } )
             > threshold )
        {
            sum += glm::vec3(
                srgb_to_linear( pixels[ index ] ),
                srgb_to_linear( pixels[ index + 1UZ ] ),
                srgb_to_linear( pixels[ index + 2UZ ] )
            );
            ++count;
        }
    }
    return { count > 0U ? sum / static_cast< float32 >( count ) : sum, count };
}

TEST_F( SpectralRenderingTest, PrismSpreadsTheSunIntoASpectrum )
{
    // An SF11 prism with a 60 degree apex pointing up (+z), running along y, at the origin.
    // The camera looks up through its left face at 33 degrees, close to minimum deviation.
    auto const prism_from_unit
        = glm::scale( glm::mat4( 1.0F ), glm::vec3( 1.0F, 2.0F, std::sqrt( 0.75F ) ) );
    auto const left_normal    = glm::vec3( -std::sqrt( 0.75F ), 0.0F, 0.5F );
    auto const right_normal   = glm::vec3( +std::sqrt( 0.75F ), 0.0F, 0.5F );
    auto const elevation      = glm::radians( 33.0F );
    auto const view_direction = glm::vec3( std::cos( elevation ), 0.0F, std::sin( elevation ) );

    // Snell's law through both faces at 550 nm gives where the sun has to be to be seen
    // through the middle of the image in green light.
    auto const n       = sellmeier_ior( schott_sf11, 550.0F );
    auto const inside  = glm::refract( view_direction, left_normal, 1.0F / n );
    auto const leaving = glm::refract( inside, -right_normal, n );
    ASSERT_GT( glm::length( leaving ), 0.5F ) << "Total internal reflection";

    auto scene = Scene{
        .meshes = { triangular_prism_mesh( ) },
        .materials
        = { { .name = "SF11", .surface = Surface::Dielectric, .ior_n = sellmeier_ior( schott_sf11 ) } },
        .instances = { { .mesh = 0U, .material = 0U, .world_from_object = prism_from_unit } },
        .lighting  = {
             .sun
            = Sun{ .direction_to_sun = leaving, .irradiance_w_m2_nm = spectra( ).solar_direct_w_m2_nm },
             .sky_radiance_w_m2_sr_nm = constant_spectrum( 0.0F ),
        },
    };

    constexpr auto size = glm::uvec2{ 160U, 160U };
    auto const     settings = RenderSettings{
            .view = {
                .eye      = -4.0F * view_direction,
                .look_at  = { 0.0F, 0.0F, 0.0F },
                .vertical = { 0.0F, 0.0F, 1.0F },
                .fov_y    = glm::radians( 16.0F ),
        },
            .exposure_ev100 = 29.0F,
    };
    auto const pixels = render( scene, settings, size, 1024U );
    ASSERT_FALSE( pixels.empty( ) );

    // The rows where the sun shows, top to bottom.
    constexpr auto threshold = uint8{ 40U };
    auto           lit_rows  = std::vector< std::pair< uint32, glm::vec3 > >{ };
    auto           widest    = 0U;
    for ( auto y = 0U; y < size.y; ++y )
    {
        auto const [ color, count ] = lit_pixels_in_row( pixels, size, y, threshold );
        if ( count > 0U )
        {
            lit_rows.emplace_back( y, color );
            widest = std::max( widest, count );
        }
    }
    ASSERT_GE( lit_rows.size( ), 4U ) << "The sun isn't seen through the prism";

    // Spread into a strip several times taller than the sun is wide.
    EXPECT_GT( lit_rows.size( ), 3U * widest );

    // Blue bends the most, so it comes from higher up: blue at the top, red at the bottom.
    auto const& top    = lit_rows.front( ).second;
    auto const& bottom = lit_rows.back( ).second;
    EXPECT_GT( top.b, top.r ) << "top row " << lit_rows.front( ).first;
    EXPECT_GT( bottom.r, bottom.b ) << "bottom row " << lit_rows.back( ).first;

    // And the middle of the image is green, where the sun was put for 550 nm.
    auto const middle = average_linear( pixels, size, glm::ivec2( size / 2U ), 1 );
    EXPECT_GT( middle.g, middle.r );
    EXPECT_GT( middle.g, middle.b );
}

} // namespace
} // namespace ltb::ems

namespace ltb::ems
{
namespace
{

/// \brief A box from `low` to `high`.
auto box_instance( uint32 const material, glm::vec3 const low, glm::vec3 const high ) -> Instance
{
    auto const transform
        = glm::scale( glm::translate( glm::mat4( 1.0F ), 0.5F * ( low + high ) ), high - low );
    return { .mesh = 0U, .material = material, .world_from_object = transform };
}

/// \brief The fraction of a Lambertian emitter's radiance that a point receives as
///        irradiance from a rectangle parallel to it, `a` by `b`, at height `c`, with a corner
///        straight above it: pi times the view factor of a differential area to the rectangle
///        (Howell, A Catalog of Radiation Heat Transfer Configuration Factors, B-3).
auto corner_view_irradiance( float64 const a, float64 const b, float64 const c ) -> float64
{
    auto const x  = a / c;
    auto const y  = b / c;
    auto const sx = std::sqrt( 1.0 + ( x * x ) );
    auto const sy = std::sqrt( 1.0 + ( y * y ) );
    return 0.5 * ( ( x / sx ) * std::atan( y / sx ) + ( y / sy ) * std::atan( x / sy ) );
}

/// \brief The display luma of the floor at the middle of the image.
auto floor_luma( std::vector< uint8 > const& pixels, glm::uvec2 const size ) -> float32
{
    auto const rendered = average_linear( pixels, size, glm::ivec2( size / 2U ), 2 );
    return ( 0.2126F * rendered.r ) + ( 0.7152F * rendered.g ) + ( 0.0722F * rendered.b );
}

/// \brief Looking down at the origin from 0.8 m up, steeply enough that the pixels
///        `floor_luma` averages cover only a few centimeters of floor.
auto floor_settings( float32 const floor_luminance ) -> RenderSettings
{
    return {
        .view           = { .eye = { 0.0F, -1.0F, 0.8F }, .look_at = { 0.0F, 0.0F, 0.0F } },
        .exposure_ev100 = exposure_for( floor_luminance, 0.5F ),
    };
}

TEST_F( SpectralRenderingTest, EmittersLightDiffuseSurfaces )
{
    // A 2 x 2 m lamp panel 1 m above a grey floor, in a black sky: the floor's radiance is
    // albedo / pi times the irradiance from four corner rectangles. (A much larger lamp
    // would converge slowly: points on it are picked by area, not by solid angle.)
    constexpr auto size      = glm::uvec2{ 32U, 32U };
    constexpr auto albedo    = 0.3F;
    constexpr auto luminance = 5000.0F;
    auto const&    cmfs      = spectra( ).cie_1931;

    auto const scene = Scene{
        .meshes    = { unit_box_mesh( ) },
        .materials = {
            Material{ .name = "floor", .albedo = constant_spectrum( albedo ) },
            Material{
                .name                = "lamp",
                .albedo              = constant_spectrum( 0.0F ),
                .emission_w_m2_sr_nm = radiance_with_luminance( spectra( ).illuminant_fl2, cmfs, luminance ),
            },
        },
        .instances = {
            box_instance( 0U, { -10.0F, -10.0F, -1.0F }, { 10.0F, 10.0F, 0.0F } ),
            box_instance( 1U, { -1.0F, -1.0F, 1.0F }, { 1.0F, 1.0F, 1.001F } ),
        },
        .lighting = { .sky_radiance_w_m2_sr_nm = constant_spectrum( 0.0F ) },
    };
    auto const expected_luminance = static_cast< float32 >(
        albedo * luminance * 4.0 * corner_view_irradiance( 1.0, 1.0, 1.0 ) / std::numbers::pi
    );

    auto const pixels = render( scene, floor_settings( expected_luminance ), size, 1024U );
    ASSERT_FALSE( pixels.empty( ) );
    EXPECT_NEAR( floor_luma( pixels, size ), 0.5F, 0.015F );
}

TEST_F( SpectralRenderingTest, SunlightPassesThroughGlass )
{
    // A clear pane between the sun and a dark floor: the floor gets the sun's irradiance
    // (times the cosine of its angle) times the pane's transmittance, (1 - R)^2 with R the
    // Fresnel reflectance at the sun's angle, and the absorption along the (unbent) shadow
    // ray. Multiple reflections inside the pane are left out. The floor is dark so light
    // bouncing between it and the pane hardly adds anything. At 60 degrees the light inside
    // the pane is past glass's critical angle for the outside angle (42 degrees): it still
    // comes out, at the inside angle it refracted to.
    constexpr auto size       = glm::uvec2{ 32U, 32U };
    constexpr auto albedo     = 0.1F;
    constexpr auto n          = 1.5F;
    constexpr auto absorption = 2.0F; // Per meter, through 0.1 m.
    constexpr auto thickness  = 0.1F;
    auto const&    cmfs       = spectra( ).cie_1931;
    auto const     sun        = constant_spectrum( 1.0F );

    for ( auto const degrees : { 0.0F, 60.0F } )
    {
        auto const angle = glm::radians( degrees );
        auto const scene = Scene{
            .meshes    = { unit_box_mesh( ) },
            .materials = {
                Material{ .name = "floor", .albedo = constant_spectrum( albedo ) },
                Material{
                    .name             = "pane",
                    .surface          = Surface::Dielectric,
                    .ior_n            = constant_spectrum( n ),
                    .absorption_per_m = constant_spectrum( absorption ),
                },
            },
            .instances = {
                box_instance( 0U, { -10.0F, -10.0F, -1.0F }, { 10.0F, 10.0F, 0.0F } ),
                // Wide enough towards the sun to cover the floor in view.
                box_instance( 1U, { -2.0F, -2.0F, 1.5F }, { 6.0F, 2.0F, 1.5F + thickness } ),
            },
            .lighting = {
                .sun = Sun{
                    .direction_to_sun   = { std::sin( angle ), 0.0F, std::cos( angle ) },
                    .irradiance_w_m2_nm = sun,
                },
                .sky_radiance_w_m2_sr_nm = constant_spectrum( 0.0F ),
            },
        };
        auto const cosine      = std::cos( angle );
        auto const reflectance = fresnel_dielectric( cosine, 1.0F, n );
        auto const transmittance
            = std::pow( 1.0F - reflectance, 2.0F ) * std::exp( -absorption * thickness / cosine );
        auto const expected_luminance = albedo / glm::pi< float32 >( ) * cosine * transmittance
                                      * luminance_cd_m2( sun, cmfs );

        auto const pixels = render( scene, floor_settings( expected_luminance ), size, 256U );
        ASSERT_FALSE( pixels.empty( ) );
        EXPECT_NEAR( floor_luma( pixels, size ), 0.5F, 0.015F ) << degrees << " degrees";
    }
}

TEST_F( SpectralRenderingTest, EverythingAtOneTemperatureLooksTheSame )
{
    // Kirchhoff's law: inside an enclosure at one temperature, every surface glows exactly
    // as much as it fails to reflect, so all of them show blackbody radiance, whatever they
    // are made of. Here the sky is the enclosure.
    constexpr auto size        = glm::uvec2{ 32U, 32U };
    constexpr auto temperature = 300.0F;
    auto const&    thermal     = band( BandId::ThermalInfrared );
    auto const     sensor      = band_sensor( thermal, spectra( ).cie_1931 );
    auto const     blackbody   = blackbody_spectrum( sensor.grid, temperature );
    auto const     sky         = Lighting{ .sky_radiance_w_m2_sr_nm = blackbody };
    auto const     expected    = glm::vec3(
        integrate_product( blackbody, sensor.channels[ 0 ], sensor.grid ),
        integrate_product( blackbody, sensor.channels[ 1 ], sensor.grid ),
        integrate_product( blackbody, sensor.channels[ 2 ], sensor.grid )
    );
    auto const settings = furnace_settings( 100.0F, 0.5F );

    auto const materials = std::vector< Material >{
        { .name = "grey", .albedo = constant_spectrum( 0.4F ), .temperature_k = temperature },
        {
            .name          = "metal",
            .surface       = Surface::Conductor,
            .ior_n         = constant_spectrum( 3.0F ),
            .ior_k         = constant_spectrum( 2.0F ),
            .temperature_k = temperature,
        },
        {
            .name          = "rough metal",
            .surface       = Surface::Conductor,
            .ior_n         = constant_spectrum( 3.0F ),
            .ior_k         = constant_spectrum( 2.0F ),
            .roughness     = 0.5F,
            .temperature_k = temperature,
        },
        {
            .name             = "tinted glass",
            .surface          = Surface::Dielectric,
            .ior_n            = constant_spectrum( 1.5F ),
            .absorption_per_m = constant_spectrum( 1.0F ),
            .temperature_k    = temperature,
        },
    };
    for ( auto const& material : materials )
    {
        auto const channels
            = render_channels( furnace_scene( material, sky ), sensor, settings, size, 1024U );
        ASSERT_FALSE( channels.empty( ) );
        auto const box = average_channels( channels, size, glm::ivec2( size / 2U ), 2 );
        for ( auto channel = 0; channel < 3; ++channel )
        {
            EXPECT_NEAR( box[ channel ] / expected[ channel ], 1.0F, 0.02F )
                << material.name << " channel " << channel;
        }
    }

    // A cold box shows only what it reflects: darker.
    auto cold          = materials.front( );
    cold.temperature_k = 0.0F;
    auto const channels
        = render_channels( furnace_scene( cold, sky ), sensor, settings, size, 256U );
    ASSERT_FALSE( channels.empty( ) );
    EXPECT_NEAR(
        average_channels( channels, size, glm::ivec2( size / 2U ), 2 ).y / expected.y,
        0.4F,
        0.02F
    );
}

TEST_F( SpectralRenderingTest, DiffractionBlursLongWavelengths )
{
    // A small bright box in a dark sky: with a 0.3 m sensor the box is sharp in thermal
    // infrared (10 um / 0.3 m = 33 urad), and spread over the whole image at 3 m (radio).
    constexpr auto size    = glm::uvec2{ 32U, 32U };
    auto const     emitter = Material{
            .name                = "glow",
            .albedo              = constant_spectrum( 0.0F ),
            .emission_w_m2_sr_nm = constant_spectrum( 1.0F ),
    };
    auto settings       = furnace_settings( 100.0F, 0.5F );
    settings.aperture_m = 0.3F;
    auto const scene    = furnace_scene( emitter, Lighting{ } );

    // How bright the corner is next to the center, in each band.
    auto       corner_to_center = std::array< float32, 2 >{ };
    auto const ids              = std::array{ BandId::ThermalInfrared, BandId::Radio };
    for ( auto index = 0UZ; index < ids.size( ); ++index )
    {
        auto const sensor   = band_sensor( band( ids[ index ] ), spectra( ).cie_1931 );
        auto const channels = render_channels( scene, sensor, settings, size, 1024U );
        ASSERT_FALSE( channels.empty( ) );
        auto const center = average_channels( channels, size, glm::ivec2( size / 2U ), 1 );
        auto const corner = average_channels( channels, size, { 2, 2 }, 1 );
        corner_to_center[ index ]
            = ( corner.x + corner.y + corner.z ) / ( center.x + center.y + center.z );
    }
    EXPECT_LT( corner_to_center[ 0 ], 1e-3F );
    // Cut off at 90 degrees, a pattern much wider than the hemisphere is a cosine lobe: the
    // corner (25 degrees off axis) sees cos(25) = 0.9 of what the center does.
    EXPECT_NEAR( corner_to_center[ 1 ], 0.9F, 0.12F );
}

TEST_F( SpectralRenderingTest, RadioHearsWhatIsBehindIt )
{
    // A glowing square face behind the camera, in a black sky: the average radiance over all
    // directions is its radiance times its solid angle over 4 pi, whatever the camera looks
    // at. A square of side 2a seen face-on from distance d subtends 4 asin(a^2 / (a^2 + d^2)).
    constexpr auto size      = glm::uvec2{ 16U, 16U };
    constexpr auto half_side = 0.25;
    constexpr auto distance  = 4.0;
    auto const     emitter   = Material{
              .name                = "glow",
              .albedo              = constant_spectrum( 0.0F ),
              .emission_w_m2_sr_nm = constant_spectrum( 1.0F ),
    };
    auto const scene = Scene{
        .meshes    = { unit_box_mesh( ) },
        .materials = { emitter },
        .instances = { box_instance(
            0U,
            { -half_side, -distance - 0.5, -half_side },
            { half_side, -distance, half_side }
        ) },
        .lighting  = { .sky_radiance_w_m2_sr_nm = constant_spectrum( 0.0F ) },
    };
    auto const settings = RenderSettings{
        .view       = { .eye = { 0.0F, 0.0F, 0.0F }, .look_at = { 0.0F, 1.0F, 0.0F } },
        .aperture_m = 0.3F,
    };
    auto const sensor = band_sensor( band( BandId::Radio ), spectra( ).cie_1931 );
    auto const surroundings
        = render_channels( scene, sensor, settings, size, 256U, Accumulated::Surroundings );
    ASSERT_FALSE( surroundings.empty( ) );

    auto average = glm::dvec3{ 0.0 };
    for ( auto const& pixel : surroundings )
    {
        average += glm::dvec3( pixel );
    }
    average /= static_cast< float64 >( surroundings.size( ) );

    auto const solid_angle
        = 4.0
        * std::asin(
              half_side * half_side / ( ( half_side * half_side ) + ( distance * distance ) )
        );
    auto const fraction = solid_angle / ( 4.0 * glm::pi< float64 >( ) );
    for ( auto channel = 0; channel < 3; ++channel )
    {
        auto const expected = fraction * static_cast< float64 >( sensor.display_scale )
                            * static_cast< float64 >( integrate_product(
                                constant_spectrum( 1.0F ),
                                sensor.channels[ static_cast< size_t >( channel ) ],
                                sensor.grid
                            ) );
        EXPECT_NEAR( average[ channel ], expected, 0.03 * expected ) << "channel " << channel;
    }
}

} // namespace
} // namespace ltb::ems
