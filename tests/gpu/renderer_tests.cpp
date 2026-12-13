// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/renderer.hpp"

// project
#include "ray_tracing_gpu_fixture.hpp"
#include "ltb/ems/test_scene.hpp"

// external
#include <glm/glm.hpp>

// standard
#include <algorithm>
#include <cmath>
#include <numeric>
#include <ranges>
#include <unordered_set>

namespace ltb::ems
{
namespace
{

constexpr auto image_size = glm::uvec2{ 64U, 48U };

using Pixel = glm::u8vec4;

auto pixel_at(
    std::vector< uint8 > const& pixels,
    glm::uvec2 const            size,
    uint32 const                x,
    uint32 const                y
) -> Pixel
{
    auto const index = ( ( y * size.x ) + x ) * 4U;
    return { pixels[ index ], pixels[ index + 1U ], pixels[ index + 2U ], pixels[ index + 3U ] };
}

/// \brief The mean absolute difference between two images' channels (0 to 255).
auto mean_difference( std::vector< uint8 > const& a, std::vector< uint8 > const& b ) -> double
{
    auto const total = std::transform_reduce(
        a.begin( ),
        a.end( ),
        b.begin( ),
        0.0,
        std::plus{ },
        []( uint8 const x, uint8 const y ) {
            return std::abs( static_cast< double >( x ) - static_cast< double >( y ) );
        }
    );
    return total / static_cast< double >( a.size( ) );
}

auto settings_with( ViewMode const mode ) -> RenderSettings
{
    return { .view = to_view( OrbitCamera{ } ), .mode = mode };
}

class RendererTest : public RayTracingGpuTest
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

        auto scene = test_scene( spectra_.value( ) );
        ASSERT_TRUE( scene.has_value( ) ) << scene.error( ).error_message( );
        test_scene_.emplace( std::move( scene.value( ) ) );
    }

    auto create_renderer( glm::uvec2 const size = image_size ) -> utils::Result< Renderer >
    {
        return create_renderer( test_scene_.value( ), size );
    }

    auto create_renderer( Scene const& scene, glm::uvec2 const size = image_size )
        -> utils::Result< Renderer >
    {
        return Renderer::create(
            gpu( ),
            command_pool( ),
            queue( ),
            scene,
            visible_sensor( spectra_->cie_1931 ),
            size
        );
    }

    auto render( Renderer& renderer, RenderSettings const& settings, uint32 const samples )
        -> std::vector< uint8 >
    {
        auto pixels
            = renderer
                  .render_and_read_pixels( gpu( ), command_pool( ), queue( ), settings, samples );
        EXPECT_TRUE( pixels.has_value( ) ) << pixels.error( ).error_message( );
        return pixels.value_or( std::vector< uint8 >{ } );
    }

private:
    std::optional< StandardSpectra > spectra_    = std::nullopt;
    std::optional< Scene >           test_scene_ = std::nullopt;
};

TEST_F( RendererTest, RendersTheTestScene )
{
    auto renderer = create_renderer( );
    ASSERT_TRUE( renderer.has_value( ) ) << renderer.error( ).error_message( );
    EXPECT_EQ( renderer->size( ), image_size );
    EXPECT_EQ( renderer->sample_count( ), 0U );

    auto const pixels = render( renderer.value( ), settings_with( ViewMode::Shaded ), 4U );
    ASSERT_EQ( pixels.size( ), image_size.x * image_size.y * 4U );
    EXPECT_EQ( renderer->sample_count( ), 4U );

    auto const colors = pixels | std::views::chunk( 4 )
                      | std::views::transform( []( auto const& p ) {
                            return ( p[ 0 ] << 16 ) | ( p[ 1 ] << 8 ) | p[ 2 ];
                        } )
                      | std::ranges::to< std::unordered_set >( );
    EXPECT_GT( colors.size( ), 64U ) << "The image looks blank";
}

TEST_F( RendererTest, RejectsAnEmptyImage )
{
    auto const renderer = create_renderer( { 0U, 48U } );
    ASSERT_FALSE( renderer.has_value( ) );
    EXPECT_NE( renderer.error( ).error_message( ).find( "at least 1x1 pixels" ), std::string::npos )
        << renderer.error( ).error_message( );
}

TEST_F( RendererTest, RejectsAnInvalidScene )
{
    auto const renderer = create_renderer( Scene{ } );
    ASSERT_FALSE( renderer.has_value( ) );
    EXPECT_NE( renderer.error( ).error_message( ).find( "no instances" ), std::string::npos )
        << renderer.error( ).error_message( );
}

TEST_F( RendererTest, RejectsZeroSamples )
{
    auto renderer = create_renderer( );
    ASSERT_TRUE( renderer.has_value( ) ) << renderer.error( ).error_message( );

    auto const pixels = renderer->render_and_read_pixels(
        gpu( ),
        command_pool( ),
        queue( ),
        settings_with( ViewMode::Shaded ),
        0U
    );
    ASSERT_FALSE( pixels.has_value( ) );
    EXPECT_NE( pixels.error( ).error_message( ).find( "at least one sample" ), std::string::npos );
}

TEST_F( RendererTest, NormalsViewShowsTheFloorFacingUp )
{
    auto renderer = create_renderer( );
    ASSERT_TRUE( renderer.has_value( ) ) << renderer.error( ).error_message( );

    auto const pixels = render( renderer.value( ), settings_with( ViewMode::Normals ), 1U );
    ASSERT_FALSE( pixels.empty( ) );

    // The bottom left corner sees the floor, whose normal (0, 0, 1) is shown as 0.5, 0.5, 1.
    auto const floor = pixel_at( pixels, image_size, 0U, image_size.y - 1U );
    EXPECT_NEAR( floor.r, 128, 1 );
    EXPECT_NEAR( floor.g, 128, 1 );
    EXPECT_EQ( floor.b, 255 );

    // The top left corner sees the sky, which has no normal.
    EXPECT_EQ( pixel_at( pixels, image_size, 0U, 0U ), ( Pixel{ 0, 0, 0, 255 } ) );
}

TEST_F( RendererTest, DepthViewIsBrighterUpClose )
{
    auto renderer = create_renderer( );
    ASSERT_TRUE( renderer.has_value( ) ) << renderer.error( ).error_message( );

    auto const pixels = render( renderer.value( ), settings_with( ViewMode::Depth ), 1U );
    ASSERT_FALSE( pixels.empty( ) );

    // Down the left edge, the floor gets further away towards the horizon.
    auto const near_floor = pixel_at( pixels, image_size, 0U, image_size.y - 1U );
    auto const far_floor  = pixel_at( pixels, image_size, 0U, image_size.y / 5U );
    EXPECT_GT( near_floor.r, far_floor.r );
    EXPECT_GT( far_floor.r, 0 );

    EXPECT_EQ( pixel_at( pixels, image_size, 0U, 0U ).r, 0 ) << "The sky has no depth";
}

TEST_F( RendererTest, AccumulationConverges )
{
    auto renderer = create_renderer( );
    ASSERT_TRUE( renderer.has_value( ) ) << renderer.error( ).error_message( );

    auto const settings  = settings_with( ViewMode::Shaded );
    auto const few       = render( renderer.value( ), settings, 4U );
    auto const more      = render( renderer.value( ), settings, 32U );
    auto const reference = render( renderer.value( ), settings, 512U );
    ASSERT_EQ( renderer->sample_count( ), 512U );

    auto const few_error  = mean_difference( few, reference );
    auto const more_error = mean_difference( more, reference );

    // Noise falls with the square root of the samples, so 8x the samples should roughly
    // halve it (less, since `more` and `reference` share samples).
    EXPECT_GT( few_error, 0.0 );
    EXPECT_LT( more_error, few_error * 0.6 ) << "few: " << few_error << ", more: " << more_error;
}

TEST_F( RendererTest, ChangingTheSettingsStartsOver )
{
    auto renderer = create_renderer( );
    ASSERT_TRUE( renderer.has_value( ) ) << renderer.error( ).error_message( );

    auto const shaded = settings_with( ViewMode::Shaded );
    auto const pixels = render( renderer.value( ), shaded, 8U );
    EXPECT_EQ( renderer->sample_count( ), 8U );

    auto const normals = render( renderer.value( ), settings_with( ViewMode::Normals ), 2U );
    EXPECT_EQ( renderer->sample_count( ), 2U );
    EXPECT_EQ( renderer->settings( ), settings_with( ViewMode::Normals ) );

    // Unchanged settings continue from the samples already there.
    auto const more_normals = render( renderer.value( ), settings_with( ViewMode::Normals ), 5U );
    EXPECT_EQ( renderer->sample_count( ), 5U );

    EXPECT_NE( pixels, normals );
}

TEST_F( RendererTest, ResizingStartsOver )
{
    auto renderer = create_renderer( );
    ASSERT_TRUE( renderer.has_value( ) ) << renderer.error( ).error_message( );

    auto const settings = settings_with( ViewMode::Shaded );
    auto const pixels   = render( renderer.value( ), settings, 4U );

    constexpr auto new_size = glm::uvec2{ 32U, 40U };
    auto const     resized  = renderer->resize( gpu( ), command_pool( ), queue( ), new_size );
    ASSERT_TRUE( resized.has_value( ) ) << resized.error( ).error_message( );
    EXPECT_EQ( renderer->size( ), new_size );
    EXPECT_EQ( renderer->sample_count( ), 0U );

    auto const resized_pixels = render( renderer.value( ), settings, 1U );
    EXPECT_EQ( resized_pixels.size( ), new_size.x * new_size.y * 4U );
}

TEST_F( RendererTest, ResizingToNothingKeepsTheOldImages )
{
    auto renderer = create_renderer( );
    ASSERT_TRUE( renderer.has_value( ) ) << renderer.error( ).error_message( );

    auto const resized = renderer->resize( gpu( ), command_pool( ), queue( ), { 32U, 0U } );
    ASSERT_FALSE( resized.has_value( ) );
    EXPECT_EQ( renderer->size( ), image_size );

    auto const pixels = render( renderer.value( ), settings_with( ViewMode::Shaded ), 1U );
    EXPECT_EQ( pixels.size( ), image_size.x * image_size.y * 4U );
}

} // namespace
} // namespace ltb::ems
