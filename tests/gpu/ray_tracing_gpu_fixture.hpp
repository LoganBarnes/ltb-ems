// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/rt/ray_tracing_setup.hpp"
#include "ltb/vlk/command_pool.hpp"
#include "ltb/vlk/objs/vulkan_gpu.hpp"

// external
#include <gtest/gtest.h>

// standard
#include <cstdlib>
#include <optional>
#include <string_view>

namespace ltb::ems
{

/// \brief True if tests have to fail, instead of skip, when no device can trace rays.
inline auto gpu_is_required( ) -> bool
{
    auto const* const require_gpu = std::getenv( "LTB_EMS_REQUIRE_GPU" );
    return ( nullptr != require_gpu ) && ( std::string_view{ require_gpu } == "1" );
}

/// \brief Creates a windowless device that can trace rays, a command pool and a queue for
///        each test.
///
/// Tests are skipped when no device has the ray tracing extensions, or failed if
/// `LTB_EMS_REQUIRE_GPU=1`.
class RayTracingGpuTest : public ::testing::Test
{
protected:
    void SetUp( ) override
    {
        auto settings = vlk::objs::VulkanGpuSettings{ };
        vlk::enable_ray_tracing( settings );

        auto gpu = vlk::objs::VulkanGpu::create( std::move( settings ) );
        if ( !gpu )
        {
            if ( gpu_is_required( ) )
            {
                FAIL( ) << "No Vulkan device that can trace rays (LTB_EMS_REQUIRE_GPU=1): "
                        << gpu.error( ).error_message( );
            }
            GTEST_SKIP( ) << "No Vulkan device that can trace rays: "
                          << gpu.error( ).error_message( );
        }
        gpu_.emplace( std::move( gpu.value( ) ) );

        auto const& queues = gpu_->device( ).queues( );
        ASSERT_TRUE( queues.contains( vlk::QueueType::Graphics ) );
        queue_ = queues.at( vlk::QueueType::Graphics );

        auto command_pool = vlk::CommandPool::create( gpu_->device( ) );
        ASSERT_TRUE( command_pool.has_value( ) ) << command_pool.error( ).error_message( );
        command_pool_.emplace( std::move( command_pool.value( ) ) );
    }

    // Only valid once `SetUp()` has succeeded (i.e. inside a test that wasn't skipped).
    [[nodiscard( "Const getter" )]]
    auto gpu( ) const -> vlk::objs::VulkanGpu const&
    {
        return gpu_.value( );
    }

    [[nodiscard( "Const getter" )]]
    auto command_pool( ) const -> vlk::CommandPool const&
    {
        return command_pool_.value( );
    }

    [[nodiscard( "Const getter" )]]
    auto queue( ) const -> vk::Queue
    {
        return queue_;
    }

private:
    // Declared in the order they are created, so they are destroyed in reverse.
    std::optional< vlk::objs::VulkanGpu > gpu_          = std::nullopt;
    vk::Queue                             queue_        = nullptr;
    std::optional< vlk::CommandPool >     command_pool_ = std::nullopt;
};

} // namespace ltb::ems
