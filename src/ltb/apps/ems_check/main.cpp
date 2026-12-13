// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////

// Renders the scene without a window, checks that something was drawn and that Vulkan
// reported no validation errors, and optionally saves the image.

// project
#include "ltb/ems/image_io.hpp"
#include "ltb/ems/renderer.hpp"
#include "ltb/rt/ray_tracing_setup.hpp"
#include "ltb/vlk/check.hpp"

// external
#include <cxxopts.hpp>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/spdlog.h>

// standard
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_set>

namespace ltb::ems
{
namespace
{

struct CheckOptions
{
    glm::uvec2 size = { 640U, 480U };

    /// \brief Where the camera is on its circle around the scene, in degrees.
    float32 camera_angle = 30.0F;

    std::optional< std::filesystem::path > screenshot = std::nullopt;
};

constexpr auto direction_to_light = glm::vec3( 0.5F, -0.3F, 1.0F );

/// \brief A traced image of the test scene has hundreds of colors. Fewer than this means
///        nothing (or only the sky) was drawn.
constexpr auto min_distinct_colors = 64UZ;

/// \brief Counts the validation layer's error messages (debug builds only: release builds
///        don't load the layer).
class ValidationErrorCounter : public spdlog::sinks::base_sink< std::mutex >
{
public:
    [[nodiscard( "Const getter" )]]
    auto count( ) const -> uint64
    {
        return count_.load( );
    }

protected:
    auto sink_it_( spdlog::details::log_msg const& message ) -> void override
    {
        auto const text = std::string_view{ message.payload.data( ), message.payload.size( ) };
        if ( ( message.level >= spdlog::level::err ) && text.contains( "Validation" ) )
        {
            ++count_;
        }
    }

    auto flush_( ) -> void override
    {
    }

private:
    std::atomic< uint64 > count_ = 0U;
};

auto count_distinct_colors( std::vector< uint8 > const& rgba ) -> size_t
{
    auto colors = std::unordered_set< uint32 >{ };
    for ( auto index = 0UZ; ( index + 3UZ ) < rgba.size( ); index += 4UZ )
    {
        colors.insert(
            ( uint32{ rgba[ index ] } << 16U ) | ( uint32{ rgba[ index + 1UZ ] } << 8U )
            | uint32{ rgba[ index + 2UZ ] }
        );
    }
    return colors.size( );
}

auto run_check( CheckOptions const& options, ValidationErrorCounter const& validation_errors )
    -> utils::Result< void >
{
    auto gpu_settings = vlk::objs::VulkanGpuSettings{ };
    vlk::enable_ray_tracing( gpu_settings );
    LTB_CHECK( auto const gpu, vlk::objs::VulkanGpu::create( std::move( gpu_settings ) ) );
    spdlog::info( "GPU: {}", gpu.physical_device( ).properties( ).deviceName.data( ) );

    auto const& queues = gpu.device( ).queues( );
    LTB_CHECK_VALID( queues.contains( vlk::QueueType::Graphics ) );
    auto const queue = queues.at( vlk::QueueType::Graphics );

    LTB_CHECK( auto const command_pool, vlk::CommandPool::create( gpu.device( ) ) );
    LTB_CHECK( auto const renderer, Renderer::create( gpu, command_pool, queue, options.size ) );

    auto const constants = make_trace_constants(
        orbit_view( glm::radians( options.camera_angle ) ),
        options.size,
        direction_to_light
    );
    LTB_CHECK(
        auto const pixels,
        renderer.trace_and_read_pixels( gpu, command_pool, queue, constants )
    );

    auto const distinct_colors = count_distinct_colors( pixels );
    spdlog::info(
        "Rendered {}x{} ({} distinct colors)",
        options.size.x,
        options.size.y,
        distinct_colors
    );

    if ( options.screenshot )
    {
        LTB_CHECK( write_png( *options.screenshot, options.size, pixels ) );
        spdlog::info( "Wrote {}", options.screenshot->string( ) );
    }

    LTB_CHECK_VALID( distinct_colors >= min_distinct_colors );
    LTB_CHECK_VALID( 0U == validation_errors.count( ) );

    return utils::success( );
}

auto parse_options( int32 const argc, char const* const* const argv )
    -> std::optional< CheckOptions >
{
    auto parser
        = cxxopts::Options( "ems-check", "Renders the scene without a window and checks it" );

    auto defaults = CheckOptions{ };

    // clang-format off
    parser.add_options( )
        ( "width", "Image width in pixels", cxxopts::value< uint32 >( )->default_value( std::to_string( defaults.size.x ) ) )
        ( "height", "Image height in pixels", cxxopts::value< uint32 >( )->default_value( std::to_string( defaults.size.y ) ) )
        ( "angle", "Camera angle around the scene in degrees", cxxopts::value< float32 >( )->default_value( std::to_string( defaults.camera_angle ) ) )
        ( "screenshot", "Write the image to this PNG file", cxxopts::value< std::string >( ) )
        ( "h,help", "Print usage" );
    // clang-format on

    auto const result = parser.parse( argc, argv );
    if ( result.count( "help" ) > 0U )
    {
        spdlog::info( "\n{}", parser.help( ) );
        return std::nullopt;
    }

    auto options = defaults;
    options.size = { result[ "width" ].as< uint32 >( ), result[ "height" ].as< uint32 >( ) };
    options.camera_angle = result[ "angle" ].as< float32 >( );
    if ( result.count( "screenshot" ) > 0U )
    {
        options.screenshot = result[ "screenshot" ].as< std::string >( );
    }
    return options;
}

} // namespace
} // namespace ltb::ems

auto main( ltb::int32 const argc, char const* argv[] ) -> int
{
    auto options = std::optional< ltb::ems::CheckOptions >{ };
    try
    {
        options = ltb::ems::parse_options( argc, argv );
    }
    catch ( std::exception const& error )
    {
        spdlog::error( "{}", error.what( ) );
        return EXIT_FAILURE;
    }
    if ( !options )
    {
        return EXIT_SUCCESS;
    }

    auto const validation_errors = std::make_shared< ltb::ems::ValidationErrorCounter >( );
    spdlog::default_logger( )->sinks( ).push_back( validation_errors );

    if ( auto result = ltb::ems::run_check( *options, *validation_errors ); !result )
    {
        spdlog::error( result.error( ).debug_error_message( ) );
        return EXIT_FAILURE;
    }

    // Objects destroyed at the end of `run_check` can also report errors.
    if ( validation_errors->count( ) > 0U )
    {
        spdlog::error( "{} validation error(s)", validation_errors->count( ) );
        return EXIT_FAILURE;
    }

    spdlog::info( "Check passed" );
    return EXIT_SUCCESS;
}
