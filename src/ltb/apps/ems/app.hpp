// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/gltf_scene.hpp"
#include "ltb/ems/material_data.hpp"
#include "ltb/ems/readout.hpp"
#include "ltb/ems/renderer.hpp"
#include "ltb/exec/update_loop.hpp"
#include "ltb/gui/imgui_glfw_vulkan_setup.hpp"
#include "ltb/vlk/objs/vulkan_command_and_sync.hpp"
#include "ltb/vlk/objs/vulkan_graphics_pipeline.hpp"
#include "ltb/vlk/objs/vulkan_presentation.hpp"
#include "ltb/window/glfw_window.hpp"

namespace ltb::ems
{

/// \brief Shows the renderer's image in a window, with a GUI to control the view.
class EmsApp
{
public:
    /// \brief What the scene is made of, for every band.
    struct SceneSources
    {
        StandardSpectra             spectra;
        std::vector< MaterialData > library;
        SceneDescription            description;
    };

    /// \brief `window` has to stay where it is for as long as the app exists.
    static auto create( window::GlfwWindow const& window ) -> utils::Result< EmsApp >;

    auto fixed_step_update( exec::UpdateLoopStatus const& status ) -> exec::UpdateRequests;
    auto frame_update( exec::UpdateLoopStatus const& status ) -> exec::UpdateRequests;

    auto on_resize( glm::ivec2 size ) -> utils::Result< void >;
    auto clean_up( ) -> utils::Result< void >;

private:
    EmsApp(
        vlk::objs::VulkanGpu              gpu,
        vk::Queue                         graphics_queue,
        vk::Queue                         present_queue,
        vlk::objs::VulkanPresentation     presentation,
        gui::ImguiGlfwVulkanSetup         imgui,
        vlk::objs::VulkanCommandAndSync   cmd_and_sync,
        Renderer                          renderer,
        vk::UniqueSampler                 sampler,
        vlk::objs::VulkanGraphicsPipeline display,
        SceneSources                      sources
    );

    /// \brief Looks through the scene's camera `index`, at its exposure in visible light.
    auto use_camera( size_t index ) -> void;

    /// \brief Renders the scene in `band` from now on.
    auto use_band( BandId band ) -> utils::Result< void >;

    /// \brief Every so often, reads the image back to choose the exposure, measure the
    ///        received power and find the source.
    auto update_readouts( ) -> utils::Result< void >;

    /// \brief Moves the exposure and black level a step towards `display_target_`.
    auto ease_display( ) -> void;

    /// \brief Makes (or drops) the base image's renderer, as the overlay needs it.
    auto update_base( ) -> utils::Result< void >;

    /// \brief How the base image is traced and shown.
    [[nodiscard( "Const getter" )]]
    auto base_settings( ) const -> RenderSettings;

    /// \brief The overlay's controls, and the source marker.
    auto configure_overlay_gui( ) -> void;

    /// \brief Points every frame's display descriptor set at the renderer's image.
    auto use_rendered_image( ) -> void;

    /// \brief Turns the camera where it stands and zooms it with the mouse, unless the GUI
    ///        is using it.
    auto handle_camera_input( ) -> void;
    auto configure_gui( ) -> void;
    auto rebuild_presentation( vlk::objs::Rebuild rebuild ) -> utils::Result< void >;
    auto render( ) -> utils::Result< void >;
    auto record_render_commands( vlk::objs::FrameInfo const& frame ) -> utils::Result< void >;

    vlk::objs::VulkanGpu              gpu_;
    vk::Queue                         graphics_queue_;
    vk::Queue                         present_queue_;
    vlk::objs::VulkanPresentation     presentation_;
    gui::ImguiGlfwVulkanSetup         imgui_;
    vlk::objs::VulkanCommandAndSync   cmd_and_sync_;
    Renderer                          renderer_;
    vk::UniqueSampler                 sampler_;
    vlk::objs::VulkanGraphicsPipeline display_;

    SceneSources sources_;
    BandId       band_ = BandId::Visible;

    /// \brief The scene's camera in use, and the view from it as the mouse moved it.
    size_t     camera_index_ = 0UZ;
    CameraView view_         = { };
    ViewMode   view_mode_    = ViewMode::Shaded;

    /// \brief The camera's exposure value at ISO 100.
    float32 exposure_ev100_ = RenderSettings{ }.exposure_ev100;

    /// \brief Whether the exposure follows the image (`auto_exposure_ev100`).
    bool auto_exposure_ = false;

    /// \brief Subtracted before the exposure while `auto_exposure_` is on (see
    ///        `auto_display_range`).
    glm::vec3 black_level_ = { 0.0F, 0.0F, 0.0F };

    /// \brief The sensor's width, m.
    float32 aperture_m_ = default_aperture_m;

    /// \brief The last `received_power_w`, for microwave and radio.
    std::optional< float32 > received_power_w_ = std::nullopt;

    /// \brief Frames since the image was last read back.
    uint32 frames_since_readout_ = 0U;

    /// \brief The display range the last readout chose while `auto_exposure_` is on. The
    ///        exposure and black level move towards it a little every frame (`ease_display`),
    ///        so a noisy image doesn't jump at every readout.
    std::optional< DisplayRange > display_target_ = std::nullopt;

    /// \brief The renderer's sample count at the last readout: fewer now means the
    ///        accumulation started over, and the display jumps straight to the new range.
    uint32 readout_sample_count_ = 0U;

    /// \brief Overlay mode: the band's image over a grey base image (visible or thermal)
    ///        rendered by `base_`, with a marker on the source (`find_source`).
    bool                       overlay_         = false;
    BandId                     base_band_       = BandId::Visible;
    float32                    overlay_opacity_ = 0.8F;
    std::optional< Renderer >  base_            = std::nullopt;
    DisplayRange               base_range_      = { };
    std::optional< glm::vec2 > source_pixel_    = std::nullopt;

    /// \brief Tracing stops once this many samples per pixel are accumulated.
    int32 max_samples_ = 1024;
};

} // namespace ltb::ems
