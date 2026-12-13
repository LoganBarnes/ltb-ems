// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/camera.hpp"
#include "ltb/rt/acceleration_structure.hpp"
#include "ltb/rt/ray_tracing_pipeline.hpp"
#include "ltb/vlk/command_pool.hpp"
#include "ltb/vlk/image_view.hpp"
#include "ltb/vlk/objs/vulkan_buffer.hpp"
#include "ltb/vlk/objs/vulkan_gpu.hpp"
#include "ltb/vlk/objs/vulkan_image.hpp"

// external
#include <glm/glm.hpp>

// standard
#include <vector>

namespace ltb::ems
{

/// \brief Traces rays into the scene and writes the result to an image (the target) that
///        a window can draw or the host can read back. Used by both the windowed app and the
///        headless check, so they always render the same thing.
///
/// The target stays in `target_layout` for its whole life.
class Renderer
{
public:
    static constexpr auto target_format = vk::Format::eR8G8B8A8Unorm;
    static constexpr auto target_layout = vk::ImageLayout::eGeneral;

    /// \brief Builds the scene's acceleration structures on `queue` (with command buffers
    ///        from `command_pool`) and creates a target of `size` pixels. `gpu` must have
    ///        been created with `vlk::enable_ray_tracing`.
    static auto create(
        vlk::objs::VulkanGpu const& gpu,
        vlk::CommandPool const&     command_pool,
        vk::Queue                   queue,
        glm::uvec2                  size
    ) -> utils::Result< Renderer >;

    /// \brief Replaces the target with one of `size` pixels (if it is a different size).
    ///        The GPU must not be using the old target.
    auto resize(
        vlk::objs::VulkanGpu const& gpu,
        vlk::CommandPool const&     command_pool,
        vk::Queue                   queue,
        glm::uvec2                  size
    ) -> utils::Result< void >;

    /// \brief Records tracing the scene into the target. Waits for any earlier shader or
    ///        transfer reads of the target first.
    auto record_trace( vk::CommandBuffer const& commands, TraceConstants const& constants ) const
        -> void;

    /// \brief Records a barrier that makes the traced image visible to `dst_access` in
    ///        `dst_stage` (e.g. a fragment shader that samples it).
    auto record_trace_finished(
        vk::CommandBuffer const&     commands,
        vk::PipelineStageFlags const dst_stage,
        vk::AccessFlags const        dst_access
    ) const -> void;

    /// \brief Traces the scene and copies the target back to the host as tightly packed
    ///        8-bit RGBA pixels (sRGB encoded, top row first). Waits for the GPU to finish.
    auto trace_and_read_pixels(
        vlk::objs::VulkanGpu const& gpu,
        vlk::CommandPool const&     command_pool,
        vk::Queue                   queue,
        TraceConstants const&       constants
    ) const -> utils::Result< std::vector< uint8 > >;

    [[nodiscard( "Const getter" )]]
    auto size( ) const -> glm::uvec2;

    [[nodiscard( "Const getter" )]]
    auto target_view( ) const -> vk::ImageView;

private:
    /// \brief The image rays are traced into.
    struct Target
    {
        glm::uvec2             size;
        vlk::objs::VulkanImage image;
        vlk::ImageView         view;
    };

    Renderer(
        vlk::objs::VulkanBuffer    mesh,
        vlk::AccelerationStructure mesh_structure,
        vlk::AccelerationStructure scene,
        vlk::RayTracingPipeline    pipeline,
        Target                     target
    );

    static auto create_target(
        vlk::objs::VulkanGpu const& gpu,
        vlk::CommandPool const&     command_pool,
        vk::Queue                   queue,
        glm::uvec2                  size
    ) -> utils::Result< Target >;

    static auto use_target(
        vlk::objs::VulkanGpu const&    gpu,
        vlk::RayTracingPipeline const& pipeline,
        Target const&                  target
    ) -> void;

    vlk::objs::VulkanBuffer    mesh_;
    vlk::AccelerationStructure mesh_structure_;
    vlk::AccelerationStructure scene_;
    vlk::RayTracingPipeline    pipeline_;
    Target                     target_;
};

} // namespace ltb::ems
