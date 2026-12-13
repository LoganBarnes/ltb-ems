// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/gpu_commands.hpp"

namespace ltb::ems
{

auto create_mapped_buffer(
    vlk::objs::VulkanGpu const& gpu,
    vk::DeviceSize const        size,
    vk::BufferUsageFlags const  usage
) -> utils::Result< vlk::objs::VulkanBuffer >
{
    return vlk::objs::VulkanBuffer::create(
        gpu,
        {
            .layout       = { .total_size = size },
            .buffer_usage = usage,
            .memory_properties
            = vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
            .store_mapped_value = true,
        }
    );
}

} // namespace ltb::ems
