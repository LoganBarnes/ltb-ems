// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "app.hpp"

// project
#include "ltb/ems/ltb_ems_config.hpp"
#include "ltb/ems/test_scene.hpp"
#include "ltb/exec/app_defaults.hpp"
#include "ltb/gui/imgui.hpp"
#include "ltb/rt/ray_tracing_setup.hpp"
#include "ltb/vlk/check.hpp"

// external
#include <spdlog/spdlog.h>

// standard
#include <ranges>
#include <vector>

namespace ltb::ems
{
namespace
{

/// \brief How far the camera turns per pixel the mouse moves, in radians.
constexpr auto radians_per_pixel = 0.005F;

/// \brief Points a frame's display descriptor set at the rendered image.
struct ToDisplayWrite
{
    vk::DescriptorImageInfo const& image_info;

    auto operator( )( vk::DescriptorSet const set ) const -> vk::WriteDescriptorSet
    {
        return vk::WriteDescriptorSet{ }
            .setDstSet( set )
            .setDstBinding( 0U )
            .setDescriptorType( vk::DescriptorType::eCombinedImageSampler )
            .setImageInfo( image_info );
    }
};

/// \brief Draws the rendered image over the whole window.
auto create_display_pipeline(
    vlk::objs::VulkanGpu const&          gpu,
    vlk::objs::VulkanPresentation const& presentation
) -> utils::Result< vlk::objs::VulkanGraphicsPipeline >
{
    auto pipeline_settings = vlk::GraphicsPipelineSettings{ };
    pipeline_settings.rasterizer.setCullMode( vk::CullModeFlagBits::eNone );

    return vlk::objs::VulkanGraphicsPipeline::create( gpu, presentation, {
        .shader_modules = {
            {
                .spirv_file = config::spirv_dir_path( ) / "fullscreen.vert.spv",
                .stage      = vk::ShaderStageFlagBits::eVertex,
            },
            {
                .spirv_file = config::spirv_dir_path( ) / "display.frag.spv",
                .stage      = vk::ShaderStageFlagBits::eFragment,
            },
        },
        .descriptor_set_count = exec::max_frames_in_flight,
        .uniform_binding_sets = {
            {
                vk::DescriptorSetLayoutBinding{ }
                    .setBinding( 0U )
                    .setDescriptorType( vk::DescriptorType::eCombinedImageSampler )
                    .setDescriptorCount( 1U )
                    .setStageFlags( vk::ShaderStageFlagBits::eFragment ),
            },
        },
        .pipeline = std::move( pipeline_settings ),
    } );
}

auto to_size( vk::Extent2D const extent ) -> glm::uvec2
{
    return { extent.width, extent.height };
}

} // namespace

EmsApp::EmsApp(
    vlk::objs::VulkanGpu              gpu,
    vk::Queue const                   graphics_queue,
    vk::Queue const                   present_queue,
    vlk::objs::VulkanPresentation     presentation,
    gui::ImguiGlfwVulkanSetup         imgui,
    vlk::objs::VulkanCommandAndSync   cmd_and_sync,
    Renderer                          renderer,
    vk::UniqueSampler                 sampler,
    vlk::objs::VulkanGraphicsPipeline display
)
    : gpu_( std::move( gpu ) )
    , graphics_queue_( graphics_queue )
    , present_queue_( present_queue )
    , presentation_( std::move( presentation ) )
    , imgui_( std::move( imgui ) )
    , cmd_and_sync_( std::move( cmd_and_sync ) )
    , renderer_( std::move( renderer ) )
    , sampler_( std::move( sampler ) )
    , display_( std::move( display ) )
{
}

auto EmsApp::create( window::GlfwWindow const& window ) -> utils::Result< EmsApp >
{
    auto gpu_settings = vlk::objs::VulkanGpuSettings{ };
    vlk::enable_ray_tracing( gpu_settings );

    auto gpu_result = vlk::objs::VulkanGpu::create( window, std::move( gpu_settings ) );
    if ( !gpu_result )
    {
        return std::unexpected(
            utils::Error::append_message(
                gpu_result.error( ),
                "\nThis app needs a GPU and driver with VK_KHR_ray_tracing_pipeline and "
                "VK_KHR_acceleration_structure"
            )
        );
    }
    auto gpu = std::move( gpu_result.value( ) );
    spdlog::info( "GPU: {}", gpu.physical_device( ).properties( ).deviceName.data( ) );

    auto const& queues = gpu.device( ).queues( );
    LTB_CHECK_VALID( queues.contains( vlk::QueueType::Graphics ) );
    LTB_CHECK_VALID( queues.contains( vlk::QueueType::Surface ) );
    auto const graphics_queue = queues.at( vlk::QueueType::Graphics );
    auto const present_queue  = queues.at( vlk::QueueType::Surface );

    LTB_CHECK( auto presentation, vlk::objs::VulkanPresentation::create( gpu ) );
    LTB_CHECK( auto imgui, gui::ImguiGlfwVulkanSetup::create( window, gpu, presentation ) );
    LTB_CHECK(
        auto cmd_and_sync,
        vlk::objs::VulkanCommandAndSync::create(
            gpu,
            {
                .frame_count = exec::max_frames_in_flight,
                .image_count = static_cast< uint32 >( presentation.swapchain( ).images( ).size( ) ),
                .command_pool = { .queue_type = vlk::QueueType::Graphics },
            }
        )
    );

    LTB_CHECK( auto const spectra, load_standard_spectra( ) );
    LTB_CHECK( auto const scene, test_scene( spectra ) );
    LTB_CHECK(
        auto renderer,
        Renderer::create(
            gpu,
            cmd_and_sync.command_pool( ),
            graphics_queue,
            scene,
            spectra.cie_1931,
            to_size( presentation.swapchain( ).settings( ).extent )
        )
    );

    VK_CHECK(
        auto sampler,
        gpu.device( ).get( ).createSamplerUnique(
            vk::SamplerCreateInfo{ }
                .setMagFilter( vk::Filter::eNearest )
                .setMinFilter( vk::Filter::eNearest )
                .setAddressModeU( vk::SamplerAddressMode::eClampToEdge )
                .setAddressModeV( vk::SamplerAddressMode::eClampToEdge )
                .setAddressModeW( vk::SamplerAddressMode::eClampToEdge )
        )
    );
    LTB_CHECK( auto display, create_display_pipeline( gpu, presentation ) );

    auto app = EmsApp{
        std::move( gpu ),
        graphics_queue,
        present_queue,
        std::move( presentation ),
        std::move( imgui ),
        std::move( cmd_and_sync ),
        std::move( renderer ),
        std::move( sampler ),
        std::move( display ),
    };
    app.use_rendered_image( );
    return app;
}

auto EmsApp::use_rendered_image( ) -> void
{
    auto const image_info = vk::DescriptorImageInfo{ }
                                .setSampler( sampler_.get( ) )
                                .setImageView( renderer_.display_view( ) )
                                .setImageLayout( Renderer::image_layout );

    // Every frame in flight shows the same image.
    auto const writes = display_.descriptor_sets( ).front( ).get( )
                      | std::views::transform( ToDisplayWrite{ image_info } )
                      | std::ranges::to< std::vector >( );
    gpu_.device( ).get( ).updateDescriptorSets( writes, { } );
}

auto EmsApp::fixed_step_update( exec::UpdateLoopStatus const& status ) -> exec::UpdateRequests
{
    return status.requests;
}

auto EmsApp::frame_update( exec::UpdateLoopStatus const& status ) -> exec::UpdateRequests
{
    imgui_.new_frame( presentation_ );
    this->configure_gui( );

    if ( auto result = this->render( ); !result )
    {
        spdlog::error( "EmsApp::render() failed: {}", result.error( ).debug_error_message( ) );

        // Stop instead of failing (and logging) every frame.
        auto requests             = status.requests;
        requests.exit_update_loop = true;
        return requests;
    }

    return status.requests;
}

auto EmsApp::handle_camera_input( ) -> void
{
    auto const& io = ImGui::GetIO( );
    if ( io.WantCaptureMouse )
    {
        return;
    }

    if ( ImGui::IsMouseDragging( ImGuiMouseButton_Left ) )
    {
        // Dragging right turns the scene right, dragging up looks down on it.
        auto const delta = glm::vec2( -io.MouseDelta.x, io.MouseDelta.y ) * radians_per_pixel;
        camera_          = rotate( camera_, delta );
    }
    if ( io.MouseWheel != 0.0F )
    {
        camera_ = zoom( camera_, io.MouseWheel );
    }
}

auto EmsApp::configure_gui( ) -> void
{
    this->handle_camera_input( );

    if ( ImGui::Begin( "View" ) )
    {
        ImGui::Text( "GPU: %s", gpu_.physical_device( ).properties( ).deviceName.data( ) );
        ImGui::Text( "FPS: %.1f", static_cast< double >( ImGui::GetIO( ).Framerate ) );
        ImGui::Text( "Samples: %u", renderer_.sample_count( ) );
        ImGui::
            SliderInt( "Max samples", &max_samples_, 1, 16384, "%d", ImGuiSliderFlags_Logarithmic );

        auto mode = static_cast< int32 >( view_mode_ );
        ImGui::RadioButton( "Shaded", &mode, static_cast< int32 >( ViewMode::Shaded ) );
        ImGui::SameLine( );
        ImGui::RadioButton( "Normals", &mode, static_cast< int32 >( ViewMode::Normals ) );
        ImGui::SameLine( );
        ImGui::RadioButton( "Depth", &mode, static_cast< int32 >( ViewMode::Depth ) );
        view_mode_ = static_cast< ViewMode >( mode );

        ImGui::SliderFloat( "Exposure (EV100)", &exposure_ev100_, 0.0F, 20.0F, "%.1f" );

        ImGui::TextDisabled( "Drag to turn the camera, scroll to zoom" );
    }
    ImGui::End( );
}

auto EmsApp::on_resize( glm::ivec2 const size ) -> utils::Result< void >
{
    utils::ignore( size );
    return this->rebuild_presentation( vlk::objs::Rebuild::IfSizeChanged );
}

auto EmsApp::rebuild_presentation( vlk::objs::Rebuild const rebuild ) -> utils::Result< void >
{
    VK_CHECK( gpu_.device( ).get( ).waitIdle( ) );

    LTB_CHECK( presentation_.rebuild( gpu_, { .rebuild = rebuild } ) );

    // The rendered image stays as big as the window.
    auto const size = to_size( presentation_.swapchain( ).settings( ).extent );
    if ( size != renderer_.size( ) )
    {
        LTB_CHECK( renderer_.resize( gpu_, cmd_and_sync_.command_pool( ), graphics_queue_, size ) );
        this->use_rendered_image( );
    }

    return utils::success( );
}

auto EmsApp::clean_up( ) -> utils::Result< void >
{
    VK_CHECK( gpu_.device( ).get( ).waitIdle( ) );

    return utils::success( );
}

auto EmsApp::render( ) -> utils::Result< void >
{
    LTB_CHECK(
        auto const swapchain_status,
        cmd_and_sync_.render_frame(
            presentation_.swapchain( ),
            { .submit_queue = graphics_queue_, .present_queue = present_queue_ },
            std::bind_front( &EmsApp::record_render_commands, this )
        )
    );

    if ( vlk::objs::SwapchainStatus::NeedsRebuild == swapchain_status )
    {
        return this->rebuild_presentation( vlk::objs::Rebuild::Always );
    }
    return utils::success( );
}

auto EmsApp::record_render_commands( vlk::objs::FrameInfo const& frame ) -> utils::Result< void >
{
    auto const& commands = frame.command_buffer;

    auto const settings = RenderSettings{
        .view           = to_view( camera_ ),
        .mode           = view_mode_,
        .exposure_ev100 = exposure_ev100_
    };

    // Stops adding samples once the image has enough, unless something changed.
    auto const max_samples = static_cast< uint32 >( max_samples_ );
    if ( ( renderer_.sample_count( ) < max_samples ) || ( settings != renderer_.settings( ) ) )
    {
        renderer_.record_trace( commands, settings );
    }
    renderer_.record_trace_finished(
        commands,
        vk::PipelineStageFlagBits::eFragmentShader,
        vk::AccessFlagBits::eShaderRead
    );

    // The render pass ends when `render_pass` goes out of scope.
    LTB_CHECK(
        auto const render_pass,
        presentation_.begin_render_pass( {
            .command_buffer = frame.command_buffer,
            .image_index    = frame.image_index,
        } )
    );

    display_.bind( commands );
    LTB_CHECK( display_.bind_descriptor_sets( frame ) );

    constexpr auto fullscreen_triangle_vertices = 3U;
    commands.draw( fullscreen_triangle_vertices, 1U, 0U, 0U );

    imgui_.render( commands );

    return utils::success( );
}

} // namespace ltb::ems
