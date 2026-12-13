// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////

// Checks the spectral path tracer against answers known without it: energy conservation
// (a white furnace) and the colors of the ColorChecker computed independently by
// colour-science (`tools/spectra/generate_spectra.py`).

// project
#include "ray_tracing_gpu_fixture.hpp"
#include "ltb/ems/lighting.hpp"
#include "ltb/ems/renderer.hpp"
#include "ltb/ems/test_scene.hpp"

// external
#include <glm/gtc/matrix_transform.hpp>

// standard
#include <cmath>
#include <fstream>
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
        auto renderer = Renderer::
            create( gpu( ), command_pool( ), queue( ), scene, spectra_->cie_1931, size );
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

private:
    std::optional< StandardSpectra > spectra_ = std::nullopt;
};

/// \brief A box with the given albedo in a uniform sky, seen from the side with sky around it.
auto furnace_scene( Spectrum const& albedo, Lighting lighting ) -> Scene
{
    return {
        .meshes    = { unit_box_mesh( ) },
        .materials = { { .name = "furnace", .albedo = albedo } },
        .instances = { { .mesh = 0U, .material = 0U } },
        .lighting  = std::move( lighting ),
    };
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

} // namespace
} // namespace ltb::ems
