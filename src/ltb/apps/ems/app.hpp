// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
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
        vlk::objs::VulkanGraphicsPipeline display
    );

    /// \brief Points every frame's display descriptor set at the renderer's image.
    auto use_rendered_image( ) -> void;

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

    /// \brief Where the camera is on its circle around the scene, in radians.
    float32 camera_angle_ = 0.0F;

    /// \brief Whether the camera circles the scene on its own.
    bool orbit_ = true;
};

} // namespace ltb::ems
