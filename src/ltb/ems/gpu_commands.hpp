// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/vlk/check.hpp"
#include "ltb/vlk/command_buffer.hpp"
#include "ltb/vlk/command_pool.hpp"
#include "ltb/vlk/objs/vulkan_buffer.hpp"
#include "ltb/vlk/objs/vulkan_gpu.hpp"

// standard
#include <functional>

namespace ltb::ems
{

/// \brief Records commands into a new command buffer from `command_pool` with `record`
///        (called with a `vk::CommandBuffer const&`, returning `utils::Result< void >`),
///        submits them to `queue` and waits for them to finish.
template < typename Record >
auto run_commands(
    vlk::objs::VulkanGpu const& gpu,
    vlk::CommandPool const&     command_pool,
    vk::Queue const             queue,
    Record&&                    record
) -> utils::Result< void >
{
    LTB_CHECK(
        auto const command_buffer,
        vlk::CommandBuffer::create( gpu.device( ), command_pool )
    );
    auto const& commands = command_buffer.get( );

    VK_CHECK( commands.begin(
        vk::CommandBufferBeginInfo{ }.setFlags( vk::CommandBufferUsageFlagBits::eOneTimeSubmit )
    ) );
    LTB_CHECK( std::invoke( std::forward< Record >( record ), commands ) );
    VK_CHECK( commands.end( ) );

    VK_CHECK( queue.submit( vk::SubmitInfo{ }.setCommandBuffers( commands ), nullptr ) );
    VK_CHECK( queue.waitIdle( ) );

    return utils::success( );
}

/// \brief A buffer the host can write and read through `mapped_data()`.
auto create_mapped_buffer(
    vlk::objs::VulkanGpu const& gpu,
    vk::DeviceSize              size,
    vk::BufferUsageFlags        usage
) -> utils::Result< vlk::objs::VulkanBuffer >;

} // namespace ltb::ems
