// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/ems/scene.hpp"
#include "ltb/ems/spectral_data.hpp"
#include "ltb/rt/acceleration_structure.hpp"
#include "ltb/vlk/command_pool.hpp"
#include "ltb/vlk/objs/vulkan_buffer.hpp"
#include "ltb/vlk/objs/vulkan_gpu.hpp"

// standard
#include <vector>

namespace ltb::ems
{

/// \brief A scene on the GPU: its packed data in one buffer, an acceleration structure for
///        each mesh, and one for the whole scene.
///
/// Each instance's custom index is its index in the scene, which the hit shader uses to
/// look up its `InstanceRecord`.
class GpuScene
{
public:
    /// \brief The arrays in the buffer, in order.
    enum Range : size_t
    {
        Positions,
        Indices,
        Instances,
        Materials,
        Spectra,
        LightingRange,
        Emitters,
        RangeCount,
    };

    /// \brief Uploads `scene` (which must pass `validate_scene`) with the color matching
    ///        functions that turn its light into color, and builds its acceleration structures
    ///        on `queue`. `gpu` must have been created with `vlk::enable_ray_tracing`.
    static auto create(
        vlk::objs::VulkanGpu const&   gpu,
        vlk::CommandPool const&       command_pool,
        vk::Queue                     queue,
        Scene const&                  scene,
        ColorMatchingFunctions const& cmfs
    ) -> utils::Result< GpuScene >;

    [[nodiscard( "Const getter" )]]
    auto top_level( ) const -> vlk::AccelerationStructure const&;

    /// \brief Binds one of the arrays as a storage buffer.
    [[nodiscard( "Const computation" )]]
    auto buffer_info( Range range ) const -> vk::DescriptorBufferInfo;

private:
    GpuScene(
        vlk::objs::VulkanBuffer                   buffer,
        std::vector< vlk::AccelerationStructure > bottom_levels,
        vlk::AccelerationStructure                top_level
    );

    vlk::objs::VulkanBuffer                   buffer_;
    std::vector< vlk::AccelerationStructure > bottom_levels_;
    vlk::AccelerationStructure                top_level_;
};

} // namespace ltb::ems
