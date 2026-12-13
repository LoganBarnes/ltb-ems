// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/camera.hpp"
#include "ltb/ems/gpu_scene.hpp"
#include "ltb/rt/ray_tracing_pipeline.hpp"
#include "ltb/vlk/command_pool.hpp"
#include "ltb/vlk/image_view.hpp"
#include "ltb/vlk/objs/vulkan_gpu.hpp"
#include "ltb/vlk/objs/vulkan_image.hpp"

// external
#include <glm/glm.hpp>

// standard
#include <vector>

namespace ltb::ems
{

/// \brief Path traces a scene progressively: each trace adds one sample per pixel to an
///        accumulation image (CIE XYZ for the shaded view) and writes the running average to
///        a display image (sRGB) that a window can draw or the host can read back. Used by both the
///        windowed app and the headless check, so they always render the same thing.
///
/// Accumulated samples are discarded when the settings or the size change. Both images stay
/// in `image_layout` for their whole life.
class Renderer
{
public:
    static constexpr auto accumulation_format = vk::Format::eR32G32B32A32Sfloat;
    static constexpr auto display_format      = vk::Format::eR8G8B8A8Unorm;
    static constexpr auto image_layout        = vk::ImageLayout::eGeneral;

    /// \brief Uploads `scene` with the sensor that turns its light into the displayed
    ///        channels, builds its acceleration structures on `queue` (with command buffers from
    ///        `command_pool`) and creates images of `size` pixels. `gpu` must have been
    ///        created with `vlk::enable_ray_tracing`.
    static auto create(
        vlk::objs::VulkanGpu const& gpu,
        vlk::CommandPool const&     command_pool,
        vk::Queue                   queue,
        Scene const&                scene,
        Sensor const&               sensor,
        glm::uvec2                  size
    ) -> utils::Result< Renderer >;

    /// \brief Replaces the images with ones of `size` pixels (if it is a different size),
    ///        which starts the accumulation over. The GPU must not be using the old images.
    auto resize(
        vlk::objs::VulkanGpu const& gpu,
        vlk::CommandPool const&     command_pool,
        vk::Queue                   queue,
        glm::uvec2                  size
    ) -> utils::Result< void >;

    /// \brief Records adding one sample per pixel. Starts over if `settings` differ from the
    ///        last trace's in more than the exposure (`same_samples`). Waits for earlier traces and
    ///        reads of the display image first.
    auto record_trace( vk::CommandBuffer const& commands, RenderSettings const& settings ) -> void;

    /// \brief Records a barrier that makes the display image visible to `dst_access` in
    ///        `dst_stage` (e.g. a fragment shader that samples it).
    auto record_trace_finished(
        vk::CommandBuffer const&     commands,
        vk::PipelineStageFlags const dst_stage,
        vk::AccessFlags const        dst_access
    ) const -> void;

    /// \brief Traces until `sample_count` samples per pixel are accumulated for `settings`
    ///        (continuing from the samples already there if the settings are unchanged),
    ///        then copies the display image back to the host as tightly packed 8-bit RGBA
    ///        pixels (top row first). Waits for the GPU to finish.
    auto render_and_read_pixels(
        vlk::objs::VulkanGpu const& gpu,
        vlk::CommandPool const&     command_pool,
        vk::Queue                   queue,
        RenderSettings const&       settings,
        uint32                      sample_count
    ) -> utils::Result< std::vector< uint8 > >;

    /// \brief Copies the accumulated average of each pixel's channels (for the shaded view,
    ///        `Sensor` channels times its display scale) back to the host, top row first.
    ///        Waits for the GPU to finish.
    auto read_accumulation(
        vlk::objs::VulkanGpu const& gpu,
        vlk::CommandPool const&     command_pool,
        vk::Queue                   queue
    ) const -> utils::Result< std::vector< glm::vec3 > >;

    /// \brief Copies each pixel's accumulated estimate of the average channels over all
    ///        directions around the camera (the shaded view in microwave and radio, else
    ///        zero; see `received_power_w`) back to the host, like `read_accumulation`.
    auto read_surroundings(
        vlk::objs::VulkanGpu const& gpu,
        vlk::CommandPool const&     command_pool,
        vk::Queue                   queue
    ) const -> utils::Result< std::vector< glm::vec3 > >;

    /// \brief The samples per pixel accumulated so far (counting traces that are recorded
    ///        but may not have run yet).
    [[nodiscard( "Const getter" )]]
    auto sample_count( ) const -> uint32;

    /// \brief The settings of the samples accumulated so far.
    [[nodiscard( "Const getter" )]]
    auto settings( ) const -> RenderSettings const&;

    [[nodiscard( "Const getter" )]]
    auto size( ) const -> glm::uvec2;

    [[nodiscard( "Const getter" )]]
    auto display_view( ) const -> vk::ImageView;

private:
    struct Image
    {
        vlk::objs::VulkanImage image;
        vlk::ImageView         view;
    };

    /// \brief The images rays are traced into.
    struct Targets
    {
        glm::uvec2 size;
        Image      accumulation;
        Image      display;

        /// \brief Like `accumulation`, for the average over all directions.
        Image surroundings;
    };

    /// \brief The averages accumulated in `image` (`accumulation` or `surroundings`).
    auto read_averages(
        vlk::objs::VulkanGpu const& gpu,
        vlk::CommandPool const&     command_pool,
        vk::Queue                   queue,
        vk::Image                   image
    ) const -> utils::Result< std::vector< glm::vec3 > >;

    Renderer( GpuScene scene, vlk::RayTracingPipeline pipeline, Targets targets );

    static auto create_targets(
        vlk::objs::VulkanGpu const& gpu,
        vlk::CommandPool const&     command_pool,
        vk::Queue                   queue,
        glm::uvec2                  size
    ) -> utils::Result< Targets >;

    /// \brief Starts the accumulation over if `settings` differ from the accumulated ones.
    auto use_settings( RenderSettings const& settings ) -> void;

    static auto use_targets(
        vlk::objs::VulkanGpu const&    gpu,
        vlk::RayTracingPipeline const& pipeline,
        Targets const&                 targets
    ) -> void;

    GpuScene                scene_;
    vlk::RayTracingPipeline pipeline_;
    Targets                 targets_;

    /// \brief The settings of the samples in the accumulation image.
    RenderSettings settings_     = { };
    uint32         sample_count_ = 0U;
};

} // namespace ltb::ems
