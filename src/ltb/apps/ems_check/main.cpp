// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////

// Renders the scene without a window, checks that something was drawn and that Vulkan
// reported no validation errors, and optionally saves the image.

// project
#include "ltb/ems/gltf_scene.hpp"
#include "ltb/ems/image_io.hpp"
#include "ltb/ems/readout.hpp"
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

    /// \brief The camera's exposure value at ISO 100. Without one: for visible light the
    ///        scene camera's, or else `RenderSettings`'s default; for other bands, chosen
    ///        from the image with a black level (`auto_display_range`).
    std::optional< float32 > exposure_ev100 = std::nullopt;

    /// \brief The band's key (see `bands`).
    std::string band = "visible";

    /// \brief The sensor's width, m (diffraction).
    float32 aperture_m = default_aperture_m;

    /// \brief The camera's angle around the scene, in degrees.
    float32 yaw_degrees = 30.0F;

    /// \brief The camera's angle above the horizon in degrees.
    float32 pitch_degrees = glm::degrees( OrbitCamera{ }.pitch );

    /// \brief The camera's distance from the scene's center in meters.
    float32 distance = OrbitCamera{ }.distance;

    /// \brief "test" (the built-in test scene), "first" (res/scenes/first_scene.glb) or a
    ///        glTF file.
    std::string scene = "test";

    /// \brief The scene file's camera to look through (its first, if empty). Scene files
    ///        ignore the orbit options.
    std::string camera = { };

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

/// \brief A scene in one band, and its cameras.
struct LoadedScene
{
    Scene                    scene = { };
    std::vector< NamedView > views = { };
};

auto load_scene( CheckOptions const& options, Band const& band, StandardSpectra const& spectra )
    -> utils::Result< LoadedScene >
{
    if ( options.scene == "test" )
    {
        LTB_CHECK_VALID( band.id == BandId::Visible, "The test scene only has visible light" );
        LTB_CHECK( auto scene, test_scene( spectra ) );
        return LoadedScene{ .scene = std::move( scene ) };
    }
    LTB_CHECK( auto const library, load_material_library( ) );
    auto const file
        = options.scene == "first" ? first_scene_path( ) : std::filesystem::path{ options.scene };
    LTB_CHECK( auto description, load_gltf_scene( file ) );
    LTB_CHECK( auto scene, band_scene( description, band, spectra, library ) );
    return LoadedScene{ .scene = std::move( scene ), .views = std::move( description.views ) };
}

auto choose_view( CheckOptions const& options, LoadedScene const& loaded )
    -> utils::Result< NamedView >
{
    if ( loaded.views.empty( ) )
    {
        auto camera     = OrbitCamera{ };
        camera.yaw      = glm::radians( options.yaw_degrees );
        camera.pitch    = glm::radians( options.pitch_degrees );
        camera.distance = options.distance;
        return NamedView{ .name = "orbit", .view = to_view( camera ) };
    }
    if ( options.camera.empty( ) )
    {
        return loaded.views.front( );
    }
    auto const found = std::ranges::find( loaded.views, options.camera, &NamedView::name );
    if ( found == loaded.views.end( ) )
    {
        auto names = loaded.views | std::views::transform( &NamedView::name )
                   | std::views::join_with( std::string_view{ ", " } )
                   | std::ranges::to< std::string >( );
        return LTB_MAKE_UNEXPECTED_ERROR(
            "The scene has no camera '{}' (it has {})",
            options.camera,
            names
        );
    }
    return *found;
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
    LTB_CHECK( auto const band, find_band( options.band ) );
    LTB_CHECK( auto const loaded, load_scene( options, band, spectra ) );
    auto const sensor = band_sensor( band, spectra.cie_1931 );
    LTB_CHECK(
        auto renderer,
        Renderer::create( gpu, command_pool, queue, loaded.scene, sensor, options.size )
    );
    LTB_CHECK( auto const camera, choose_view( options, loaded ) );

    auto const visible  = band.id == BandId::Visible;
    auto       settings = RenderSettings{
              .view = camera.view,
              .mode = options.view_mode,
              .exposure_ev100
        = options.exposure_ev100.value_or( ( visible ? camera.exposure_ev100 : std::nullopt )
                                               .value_or( RenderSettings{ }.exposure_ev100 ) ),
              .aperture_m = options.aperture_m,
    };
    auto const auto_exposure
        = !options.exposure_ev100 && !visible && ( options.view_mode == ViewMode::Shaded );
    if ( auto_exposure )
    {
        // All but the last sample first, to choose the display range from; the last one
        // draws the display image with it (the samples are kept).
        LTB_CHECK( renderer.render_and_read_pixels(
            gpu,
            command_pool,
            queue,
            settings,
            std::max( options.sample_count, 2U ) - 1U
        ) );
        LTB_CHECK( auto const channels, renderer.read_accumulation( gpu, command_pool, queue ) );
        if ( auto const range = auto_display_range( channels ) )
        {
            settings.exposure_ev100 = range->exposure_ev100;
            settings.black_level    = range->black_level;
        }
        spdlog::info(
            "Display range from the image: EV100 {:.1f}, black level ({:.3g}, {:.3g}, {:.3g})",
            settings.exposure_ev100,
            settings.black_level.x,
            settings.black_level.y,
            settings.black_level.z
        );
    }
    LTB_CHECK(
        auto const pixels,
        renderer.render_and_read_pixels(
            gpu,
            command_pool,
            queue,
            settings,
            auto_exposure ? std::max( options.sample_count, 2U ) : options.sample_count
        )
    );
    if ( ( options.view_mode == ViewMode::Shaded )
         && ( ( band.id == BandId::Microwave ) || ( band.id == BandId::Radio ) ) )
    {
        LTB_CHECK(
            auto const surroundings,
            renderer.read_surroundings( gpu, command_pool, queue )
        );
        auto const power = received_power_w( surroundings, band );
        spdlog::info( "Received power (one mode): {:.3g} W ({:.1f} dBm)", power, to_dbm( power ) );
    }

    auto const distinct_colors = count_distinct_colors( pixels );
    spdlog::info(
        "Rendered {}x{}, {} view, {} band, {} samples per pixel ({} distinct colors)",
        options.size.x,
        options.size.y,
        magic_enum::enum_name( options.view_mode ),
        band.name,
        renderer.sample_count( ),
        distinct_colors
    );

    if ( options.screenshot )
    {
        LTB_CHECK( write_png( *options.screenshot, options.size, pixels ) );
        spdlog::info( "Wrote {}", options.screenshot->string( ) );
    }

    // Outside visible light a dark image can be right: X-rays only reach the camera straight
    // from the tube (no scatter is modeled).
    if ( ( distinct_colors < min_distinct_colors ) && !visible
         && ( options.view_mode == ViewMode::Shaded ) )
    {
        spdlog::warn(
            "The image has only {} distinct colors: nothing in the {} band reaches the camera "
            "from here",
            distinct_colors,
            band.name
        );
    }
    else if ( distinct_colors < min_distinct_colors )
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
        ( "ev", "Exposure value at ISO 100 (default: visible light, the scene camera's or 15, which suits a sunny day; other bands, chosen from the image)", cxxopts::value< float32 >( ) )
        ( "yaw", "Camera angle around the scene in degrees", cxxopts::value< float32 >( )->default_value( std::to_string( defaults.yaw_degrees ) ) )
        ( "pitch", "Camera angle above the horizon in degrees", cxxopts::value< float32 >( )->default_value( std::to_string( defaults.pitch_degrees ) ) )
        ( "scene", "test (built-in), first (res/scenes/first_scene.glb) or a glTF file", cxxopts::value< std::string >( )->default_value( defaults.scene ) )
        ( "band", "xray, uv, visible, nir, thermal, microwave or radio", cxxopts::value< std::string >( )->default_value( defaults.band ) )
        ( "aperture", "The sensor's width in meters, which sets the blur from diffraction (0 for none)", cxxopts::value< float32 >( )->default_value( std::to_string( defaults.aperture_m ) ) )
        ( "camera", "The scene file's camera to look through (default: its first)", cxxopts::value< std::string >( )->default_value( "" ) )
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
        options.sample_count  = result[ "samples" ].as< uint32 >( );
        options.yaw_degrees   = result[ "yaw" ].as< float32 >( );
        options.pitch_degrees = result[ "pitch" ].as< float32 >( );
        options.distance      = result[ "distance" ].as< float32 >( );
        options.scene         = result[ "scene" ].as< std::string >( );
        options.camera        = result[ "camera" ].as< std::string >( );
        options.band          = result[ "band" ].as< std::string >( );
        options.aperture_m    = result[ "aperture" ].as< float32 >( );
        if ( result.count( "ev" ) > 0U )
        {
            options.exposure_ev100 = result[ "ev" ].as< float32 >( );
        }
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
