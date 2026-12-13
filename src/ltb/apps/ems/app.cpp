// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "app.hpp"

// project
#include "ltb/ems/ltb_ems_config.hpp"
#include "ltb/ems/readout.hpp"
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

/// \brief How many frames pass between reading the image back for the readouts.
constexpr auto frames_per_readout = 30U;

/// \brief How far the automatic display range moves towards its target every frame: a time
///        constant of about one readout.
constexpr auto display_easing_per_frame = 1.0F / static_cast< float32 >( frames_per_readout );

/// \brief The range of the sensor width slider, m.
constexpr auto min_aperture_m = 0.01F;
constexpr auto max_aperture_m = 10.0F;

/// \brief The display shader's push constants (`display.frag`).
struct DisplayConstants
{
    float32 overlay = 0.0F;
};

/// \brief Points binding `binding` of a frame's display descriptor set at an image.
struct ToDisplayWrite
{
    vk::DescriptorImageInfo const& image_info;
    uint32                         binding;

    auto operator( )( vk::DescriptorSet const set ) const -> vk::WriteDescriptorSet
    {
        return vk::WriteDescriptorSet{ }
            .setDstSet( set )
            .setDstBinding( binding )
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

    auto push_constants = std::vector< vk::PushConstantRange >{ };
    vlk::append_push_constant_range<
        DisplayConstants >( push_constants, vk::ShaderStageFlagBits::eFragment );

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
                vk::DescriptorSetLayoutBinding{ }
                    .setBinding( 1U )
                    .setDescriptorType( vk::DescriptorType::eCombinedImageSampler )
                    .setDescriptorCount( 1U )
                    .setStageFlags( vk::ShaderStageFlagBits::eFragment ),
            },
        },
        .uniform_push_constants = std::move( push_constants ),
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
    vlk::objs::VulkanGraphicsPipeline display,
    SceneSources                      sources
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
    , sources_( std::move( sources ) )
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

    LTB_CHECK( auto spectra, load_standard_spectra( ) );
    LTB_CHECK( auto library, load_material_library( ) );
    LTB_CHECK( auto description, load_gltf_scene( first_scene_path( ) ) );
    LTB_CHECK_VALID( !description.views.empty( ), "The scene needs a camera" );
    LTB_CHECK(
        auto const scene,
        band_scene( description, band( BandId::Visible ), spectra, library )
    );
    LTB_CHECK(
        auto renderer,
        Renderer::create(
            gpu,
            cmd_and_sync.command_pool( ),
            graphics_queue,
            scene,
            visible_sensor( spectra.cie_1931 ),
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
        SceneSources{
            .spectra     = std::move( spectra ),
            .library     = std::move( library ),
            .description = std::move( description ),
        },
    };
    app.use_rendered_image( );
    app.use_camera( 0UZ );
    return app;
}

auto EmsApp::use_camera( size_t const index ) -> void
{
    auto const& camera = sources_.description.views[ index ];
    camera_index_      = index;
    view_              = camera.view;
    if ( camera.exposure_ev100 && ( band_ == BandId::Visible ) )
    {
        exposure_ev100_ = *camera.exposure_ev100;
    }
}

auto EmsApp::use_band( BandId const id ) -> utils::Result< void >
{
    auto const& new_band = band( id );
    LTB_CHECK(
        auto const scene,
        band_scene( sources_.description, new_band, sources_.spectra, sources_.library )
    );

    VK_CHECK( gpu_.device( ).get( ).waitIdle( ) );
    LTB_CHECK(
        renderer_,
        Renderer::create(
            gpu_,
            cmd_and_sync_.command_pool( ),
            graphics_queue_,
            scene,
            band_sensor( new_band, sources_.spectra.cie_1931 ),
            to_size( presentation_.swapchain( ).settings( ).extent )
        )
    );
    this->use_rendered_image( );

    band_                 = id;
    auto_exposure_        = id != BandId::Visible;
    black_level_          = glm::vec3{ 0.0F };
    display_target_       = std::nullopt;
    received_power_w_     = std::nullopt;
    frames_since_readout_ = frames_per_readout; // Read back soon.
    source_pixel_         = std::nullopt;
    if ( !auto_exposure_ )
    {
        this->use_camera( camera_index_ );
    }
    return this->update_base( );
}

auto EmsApp::update_readouts( ) -> utils::Result< void >
{
    auto const wants_power = ( band_ == BandId::Microwave ) || ( band_ == BandId::Radio );
    if ( ( view_mode_ != ViewMode::Shaded ) || !( auto_exposure_ || wants_power || overlay_ )
         || ( renderer_.sample_count( ) == 0U )
         || ( ++frames_since_readout_ < frames_per_readout ) )
    {
        return utils::success( );
    }
    frames_since_readout_ = 0U;
    auto const restarted  = renderer_.sample_count( ) < readout_sample_count_;
    readout_sample_count_ = renderer_.sample_count( );

    LTB_CHECK(
        auto const channels,
        renderer_.read_accumulation( gpu_, cmd_and_sync_.command_pool( ), graphics_queue_ )
    );
    auto target = std::optional< DisplayRange >{ };
    if ( auto_exposure_ && ( band_ == BandId::Visible ) )
    {
        if ( auto const exposure = auto_exposure_ev100( channels, true ) )
        {
            target = DisplayRange{ .exposure_ev100 = *exposure, .black_level = glm::vec3{ 0.0F } };
        }
    }
    else if ( auto_exposure_ )
    {
        target = auto_display_range( channels );
    }
    if ( target )
    {
        if ( restarted || !display_target_ )
        {
            exposure_ev100_ = target->exposure_ev100;
            black_level_    = target->black_level;
        }
        display_target_ = target;
    }
    if ( wants_power )
    {
        LTB_CHECK(
            auto const surroundings,
            renderer_.read_surroundings( gpu_, cmd_and_sync_.command_pool( ), graphics_queue_ )
        );
        received_power_w_ = received_power_w( surroundings, band( band_ ) );
    }
    source_pixel_ = overlay_ ? find_source( channels, renderer_.size( ) ) : std::nullopt;

    // A thermal base image needs its own range.
    if ( base_ && ( base_band_ != BandId::Visible ) && ( base_->sample_count( ) > 0U ) )
    {
        LTB_CHECK(
            auto const base_channels,
            base_->read_accumulation( gpu_, cmd_and_sync_.command_pool( ), graphics_queue_ )
        );
        base_range_ = auto_display_range( base_channels ).value_or( base_range_ );
    }
    return utils::success( );
}

auto EmsApp::ease_display( ) -> void
{
    if ( !auto_exposure_ || !display_target_ )
    {
        return;
    }
    exposure_ev100_
        += ( display_target_->exposure_ev100 - exposure_ev100_ ) * display_easing_per_frame;
    black_level_ += ( display_target_->black_level - black_level_ ) * display_easing_per_frame;
}

auto EmsApp::use_rendered_image( ) -> void
{
    auto const image_info = vk::DescriptorImageInfo{ }
                                .setSampler( sampler_.get( ) )
                                .setImageView( renderer_.display_view( ) )
                                .setImageLayout( Renderer::image_layout );
    // Without an overlay the base binding is unused, but must still be valid.
    auto const base_info
        = vk::DescriptorImageInfo{ }
              .setSampler( sampler_.get( ) )
              .setImageView( base_ ? base_->display_view( ) : renderer_.display_view( ) )
              .setImageLayout( Renderer::image_layout );

    // Every frame in flight shows the same images.
    auto const& sets   = display_.descriptor_sets( ).front( ).get( );
    auto        writes = sets | std::views::transform( ToDisplayWrite{ image_info, 0U } )
                | std::ranges::to< std::vector >( );
    std::ranges::copy(
        sets | std::views::transform( ToDisplayWrite{ base_info, 1U } ),
        std::back_inserter( writes )
    );
    gpu_.device( ).get( ).updateDescriptorSets( writes, { } );
}

auto EmsApp::update_base( ) -> utils::Result< void >
{
    auto const wanted = overlay_ && ( band_ != base_band_ );
    if ( !wanted )
    {
        if ( base_ )
        {
            VK_CHECK( gpu_.device( ).get( ).waitIdle( ) );
            base_.reset( );
            this->use_rendered_image( );
        }
        return utils::success( );
    }

    auto const& base_band = band( base_band_ );
    LTB_CHECK(
        auto const scene,
        band_scene( sources_.description, base_band, sources_.spectra, sources_.library )
    );
    VK_CHECK( gpu_.device( ).get( ).waitIdle( ) );
    LTB_CHECK(
        auto base,
        Renderer::create(
            gpu_,
            cmd_and_sync_.command_pool( ),
            graphics_queue_,
            scene,
            band_sensor( base_band, sources_.spectra.cie_1931 ),
            renderer_.size( )
        )
    );
    base_.emplace( std::move( base ) );
    base_range_           = DisplayRange{ };
    frames_since_readout_ = frames_per_readout; // Read back soon.
    this->use_rendered_image( );
    return utils::success( );
}

auto EmsApp::base_settings( ) const -> RenderSettings
{
    auto settings = RenderSettings{ .view = view_, .aperture_m = aperture_m_ };
    if ( base_band_ == BandId::Visible )
    {
        settings.exposure_ev100
            = sources_.description.views[ camera_index_ ].exposure_ev100.value_or(
                RenderSettings{ }.exposure_ev100
            );
    }
    else
    {
        settings.exposure_ev100 = base_range_.exposure_ev100;
        settings.black_level    = base_range_.black_level;
    }
    return settings;
}

auto EmsApp::fixed_step_update( exec::UpdateLoopStatus const& status ) -> exec::UpdateRequests
{
    return status.requests;
}

auto EmsApp::frame_update( exec::UpdateLoopStatus const& status ) -> exec::UpdateRequests
{
    imgui_.new_frame( presentation_ );
    this->configure_gui( );
    if ( auto result = this->update_readouts( ); !result )
    {
        spdlog::error( "Couldn't read the image back: {}", result.error( ).debug_error_message( ) );
    }
    this->ease_display( );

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
        // The scene moves with the mouse: dragging right turns the camera left, dragging up
        // looks down.
        auto const delta = glm::vec2( io.MouseDelta.x, io.MouseDelta.y ) * radians_per_pixel;
        view_            = turn( view_, delta );
    }
    if ( io.MouseWheel != 0.0F )
    {
        view_ = zoom( view_, io.MouseWheel );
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

        auto const& cameras = sources_.description.views;
        if ( ImGui::BeginCombo( "Camera", cameras[ camera_index_ ].name.c_str( ) ) )
        {
            for ( auto index = 0UZ; index < cameras.size( ); ++index )
            {
                if ( ImGui::Selectable( cameras[ index ].name.c_str( ), index == camera_index_ ) )
                {
                    this->use_camera( index );
                }
            }
            ImGui::EndCombo( );
        }

        auto const& current = band( band_ );
        if ( ImGui::BeginCombo( "Band", std::string{ current.name }.c_str( ) ) )
        {
            for ( auto const& option : bands( ) )
            {
                if ( ImGui::Selectable( std::string{ option.name }.c_str( ), option.id == band_ )
                     && ( option.id != band_ ) )
                {
                    if ( auto result = this->use_band( option.id ); !result )
                    {
                        spdlog::error(
                            "Couldn't switch bands: {}",
                            result.error( ).debug_error_message( )
                        );
                    }
                }
            }
            ImGui::EndCombo( );
        }
        ImGui::TextWrapped( "%s", std::string{ current.description }.c_str( ) );
        ImGui::SliderFloat(
            "Sensor width (m)",
            &aperture_m_,
            min_aperture_m,
            max_aperture_m,
            "%.2f",
            ImGuiSliderFlags_Logarithmic
        );
        this->configure_overlay_gui( );
        if ( received_power_w_ )
        {
            ImGui::
                Text( "Signal: %.1f dBm", static_cast< float64 >( to_dbm( *received_power_w_ ) ) );
        }
        if ( ImGui::Button( "Reset camera" ) )
        {
            this->use_camera( camera_index_ );
        }
        ImGui::
            SliderInt( "Max samples", &max_samples_, 1, 16384, "%d", ImGuiSliderFlags_Logarithmic );

        auto mode = static_cast< int32 >( view_mode_ );
        ImGui::RadioButton( "Shaded", &mode, static_cast< int32 >( ViewMode::Shaded ) );
        ImGui::SameLine( );
        ImGui::RadioButton( "Normals", &mode, static_cast< int32 >( ViewMode::Normals ) );
        ImGui::SameLine( );
        ImGui::RadioButton( "Depth", &mode, static_cast< int32 >( ViewMode::Depth ) );
        view_mode_ = static_cast< ViewMode >( mode );

        ImGui::Checkbox( "Auto exposure", &auto_exposure_ );
        ImGui::BeginDisabled( auto_exposure_ );
        ImGui::SliderFloat( "Exposure (EV100)", &exposure_ev100_, -40.0F, 20.0F, "%.1f" );
        ImGui::EndDisabled( );

        ImGui::TextDisabled( "Drag to look around, scroll to zoom" );
    }
    ImGui::End( );
}

auto EmsApp::configure_overlay_gui( ) -> void
{
    auto changed = ImGui::Checkbox( "Overlay", &overlay_ );
    ImGui::BeginDisabled( !overlay_ );
    ImGui::SameLine( );
    auto base = static_cast< int32 >( base_band_ == BandId::Visible ? 0 : 1 );
    changed |= ImGui::RadioButton( "over visible", &base, 0 );
    ImGui::SameLine( );
    changed |= ImGui::RadioButton( "over thermal", &base, 1 );
    base_band_ = base == 0 ? BandId::Visible : BandId::ThermalInfrared;
    ImGui::SliderFloat( "Overlay opacity", &overlay_opacity_, 0.0F, 1.0F, "%.2f" );
    ImGui::EndDisabled( );
    if ( changed )
    {
        source_pixel_ = std::nullopt;
        if ( auto result = this->update_base( ); !result )
        {
            spdlog::
                error( "Couldn't set up the overlay: {}", result.error( ).debug_error_message( ) );
        }
    }

    // The source marker, from the band's image (pixels) to the window (ImGui's units).
    if ( overlay_ && source_pixel_ )
    {
        auto const& io     = ImGui::GetIO( );
        auto const  center = ImVec2(
            source_pixel_->x / io.DisplayFramebufferScale.x,
            source_pixel_->y / io.DisplayFramebufferScale.y
        );
        auto* const    draw_list     = ImGui::GetForegroundDrawList( );
        constexpr auto marker_radius = 18.0F;
        constexpr auto marker_color  = IM_COL32( 255, 220, 0, 255 );
        draw_list->AddCircle( center, marker_radius, marker_color, 0, 2.0F );
        draw_list->AddLine(
            ImVec2( center.x - marker_radius * 1.5F, center.y ),
            ImVec2( center.x - marker_radius * 0.5F, center.y ),
            marker_color,
            2.0F
        );
        draw_list->AddLine(
            ImVec2( center.x + marker_radius * 0.5F, center.y ),
            ImVec2( center.x + marker_radius * 1.5F, center.y ),
            marker_color,
            2.0F
        );
        draw_list->AddText(
            ImVec2( center.x + marker_radius, center.y + marker_radius ),
            marker_color,
            "source"
        );
    }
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
        if ( base_ )
        {
            LTB_CHECK(
                base_->resize( gpu_, cmd_and_sync_.command_pool( ), graphics_queue_, size )
            );
        }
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
        .view           = view_,
        .mode           = view_mode_,
        .exposure_ev100 = exposure_ev100_,
        .aperture_m     = aperture_m_,
        .black_level    = auto_exposure_ ? black_level_ : glm::vec3{ 0.0F },
    };

    // Stops adding samples once the image has enough, unless something changed (a new
    // exposure adds one more sample, which redraws the display image).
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
    if ( base_ )
    {
        auto const base = this->base_settings( );
        if ( ( base_->sample_count( ) < max_samples ) || ( base != base_->settings( ) ) )
        {
            base_->record_trace( commands, base );
        }
        base_->record_trace_finished(
            commands,
            vk::PipelineStageFlagBits::eFragmentShader,
            vk::AccessFlagBits::eShaderRead
        );
    }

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
    auto const display_constants = DisplayConstants{ .overlay = base_ ? overlay_opacity_ : 0.0F };
    commands.pushConstants(
        display_.pipeline_layout( ).get( ),
        vk::ShaderStageFlagBits::eFragment,
        0U,
        sizeof( DisplayConstants ),
        &display_constants
    );

    constexpr auto fullscreen_triangle_vertices = 3U;
    commands.draw( fullscreen_triangle_vertices, 1U, 0U, 0U );

    imgui_.render( commands );

    return utils::success( );
}

} // namespace ltb::ems
