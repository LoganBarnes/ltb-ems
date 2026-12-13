// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////

// Renders the scene without a window, checks that something was drawn and that Vulkan
// reported no validation errors, and optionally saves the image.

// project
#include "ltb/ems/image_io.hpp"
#include "ltb/ems/renderer.hpp"
#include "ltb/ems/test_scene.hpp"
#include "ltb/ems/validation_errors.hpp"
#include "ltb/rt/ray_tracing_setup.hpp"
#include "ltb/vlk/check.hpp"

// external
#include <cxxopts.hpp>
#include <magic_enum.hpp>
#include <spdlog/spdlog.h>

// standard
#include <cctype>
#include <optional>
#include <ranges>
#include <unordered_set>

namespace ltb::ems
{
namespace
{

struct CheckOptions
{
    glm::uvec2 size         = { 640U, 480U };
    uint32     sample_count = 64U;
    ViewMode   view_mode    = ViewMode::Shaded;

    /// \brief The camera's exposure value at ISO 100.
    float32 exposure_ev100 = RenderSettings{ }.exposure_ev100;

    /// \brief The camera's angle around the scene, in degrees.
    float32 yaw_degrees = 30.0F;

    /// \brief The camera's angle above the horizon in degrees.
    float32 pitch_degrees = glm::degrees( OrbitCamera{ }.pitch );

    /// \brief The camera's distance from the scene's center in meters.
    float32 distance = OrbitCamera{ }.distance;

    std::optional< std::filesystem::path > screenshot = std::nullopt;
};

/// \brief A traced image of the test scene has hundreds of colors. Fewer than this means
///        nothing (or only the sky) was drawn.
constexpr auto min_distinct_colors = 64UZ;

auto to_rgb( auto const& pixel ) -> uint32
{
    return ( uint32{ pixel[ 0 ] } << 16U ) | ( uint32{ pixel[ 1 ] } << 8U ) | uint32{ pixel[ 2 ] };
}

auto count_distinct_colors( std::vector< uint8 > const& rgba ) -> size_t
{
    return ( rgba | std::views::chunk( 4 )
             | std::views::transform( []( auto const& pixel ) { return to_rgb( pixel ); } )
             | std::ranges::to< std::unordered_set >( ) )
        .size( );
}

auto run_check( CheckOptions const& options ) -> utils::Result< void >
{
    auto gpu_settings = vlk::objs::VulkanGpuSettings{ };
    vlk::enable_ray_tracing( gpu_settings );
    LTB_CHECK( auto const gpu, vlk::objs::VulkanGpu::create( std::move( gpu_settings ) ) );
    spdlog::info( "GPU: {}", gpu.physical_device( ).properties( ).deviceName.data( ) );

    auto const& queues = gpu.device( ).queues( );
    LTB_CHECK_VALID(
        queues.contains( vlk::QueueType::Graphics ),
        "The GPU needs a graphics queue"
    );
    auto const queue = queues.at( vlk::QueueType::Graphics );

    LTB_CHECK( auto const command_pool, vlk::CommandPool::create( gpu.device( ) ) );
    LTB_CHECK( auto const spectra, load_standard_spectra( ) );
    LTB_CHECK( auto const scene, test_scene( spectra ) );
    LTB_CHECK(
        auto renderer,
        Renderer::create( gpu, command_pool, queue, scene, spectra.cie_1931, options.size )
    );

    auto camera     = OrbitCamera{ };
    camera.yaw      = glm::radians( options.yaw_degrees );
    camera.pitch    = glm::radians( options.pitch_degrees );
    camera.distance = options.distance;

    auto const settings = RenderSettings{
        .view           = to_view( camera ),
        .mode           = options.view_mode,
        .exposure_ev100 = options.exposure_ev100,
    };
    LTB_CHECK(
        auto const pixels,
        renderer.render_and_read_pixels( gpu, command_pool, queue, settings, options.sample_count )
    );

    auto const distinct_colors = count_distinct_colors( pixels );
    spdlog::info(
        "Rendered {}x{}, {} view, {} samples per pixel ({} distinct colors)",
        options.size.x,
        options.size.y,
        magic_enum::enum_name( options.view_mode ),
        renderer.sample_count( ),
        distinct_colors
    );

    if ( options.screenshot )
    {
        LTB_CHECK( write_png( *options.screenshot, options.size, pixels ) );
        spdlog::info( "Wrote {}", options.screenshot->string( ) );
    }

    if ( distinct_colors < min_distinct_colors )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "The image has only {} distinct colors (at least {} expected), so the scene "
            "probably wasn't drawn",
            distinct_colors,
            min_distinct_colors
        );
    }
    return utils::success( );
}

auto equal_ignoring_case( char const a, char const b ) -> bool
{
    return std::tolower( static_cast< unsigned char >( a ) )
        == std::tolower( static_cast< unsigned char >( b ) );
}

auto parse_view_mode( std::string const& name ) -> utils::Result< ViewMode >
{
    if ( auto const mode = magic_enum::enum_cast< ViewMode >( name, equal_ignoring_case ) )
    {
        return *mode;
    }
    return LTB_MAKE_UNEXPECTED_ERROR( "Unknown view '{}' (use shaded, normals or depth)", name );
}

/// \brief The options, or nothing if only the usage was asked for.
auto parse_options( int32 const argc, char const* const* const argv )
    -> utils::Result< std::optional< CheckOptions > >
{
    auto parser
        = cxxopts::Options( "ems-check", "Renders the scene without a window and checks it" );

    auto const defaults = CheckOptions{ };

    // clang-format off
    parser.add_options( )
        ( "width", "Image width in pixels", cxxopts::value< uint32 >( )->default_value( std::to_string( defaults.size.x ) ) )
        ( "height", "Image height in pixels", cxxopts::value< uint32 >( )->default_value( std::to_string( defaults.size.y ) ) )
        ( "samples", "Samples per pixel", cxxopts::value< uint32 >( )->default_value( std::to_string( defaults.sample_count ) ) )
        ( "view", "What to show: shaded, normals or depth", cxxopts::value< std::string >( )->default_value( "shaded" ) )
        ( "ev", "Exposure value at ISO 100 (15 suits a sunny day)", cxxopts::value< float32 >( )->default_value( std::to_string( defaults.exposure_ev100 ) ) )
        ( "yaw", "Camera angle around the scene in degrees", cxxopts::value< float32 >( )->default_value( std::to_string( defaults.yaw_degrees ) ) )
        ( "pitch", "Camera angle above the horizon in degrees", cxxopts::value< float32 >( )->default_value( std::to_string( defaults.pitch_degrees ) ) )
        ( "distance", "Camera distance from the scene's center in meters", cxxopts::value< float32 >( )->default_value( std::to_string( defaults.distance ) ) )
        ( "screenshot", "Write the image to this PNG file", cxxopts::value< std::string >( ) )
        ( "h,help", "Print usage" );
    // clang-format on

    // cxxopts reports bad arguments with exceptions, which stop here.
    try
    {
        auto const result = parser.parse( argc, argv );
        if ( result.count( "help" ) > 0U )
        {
            spdlog::info( "\n{}", parser.help( ) );
            return std::nullopt;
        }

        auto options = defaults;
        options.size = { result[ "width" ].as< uint32 >( ), result[ "height" ].as< uint32 >( ) };
        options.sample_count   = result[ "samples" ].as< uint32 >( );
        options.yaw_degrees    = result[ "yaw" ].as< float32 >( );
        options.pitch_degrees  = result[ "pitch" ].as< float32 >( );
        options.distance       = result[ "distance" ].as< float32 >( );
        options.exposure_ev100 = result[ "ev" ].as< float32 >( );
        LTB_CHECK( options.view_mode, parse_view_mode( result[ "view" ].as< std::string >( ) ) );
        if ( result.count( "screenshot" ) > 0U )
        {
            options.screenshot = result[ "screenshot" ].as< std::string >( );
        }
        return options;
    }
    catch ( cxxopts::OptionException const& error )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "Bad arguments: {}", error.what( ) );
    }
}

auto ltb_main( int32 const argc, char const* const* const argv ) -> utils::Result< void >
{
    LTB_CHECK( auto const options, parse_options( argc, argv ) );
    if ( !options )
    {
        return utils::success( );
    }

    auto const validation_errors = install_validation_error_sink( );

    LTB_CHECK( run_check( *options ) );

    // Checked after everything `run_check` made is destroyed, which can report errors too.
    if ( auto const errors = validation_errors->take_errors( ); !errors.empty( ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Vulkan reported {} validation error(s), the first: {}",
            errors.size( ),
            errors.front( )
        );
    }

    spdlog::info( "Check passed" );
    return utils::success( );
}

} // namespace
} // namespace ltb::ems

auto main( ltb::int32 const argc, char const* argv[] ) -> int
{
    if ( auto result = ltb::ems::ltb_main( argc, argv ); !result )
    {
        spdlog::error( result.error( ).error_message( ) );
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
