// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/gpu_scene.hpp"

// project
#include "ltb/rt/ray_tracing_functions.hpp"
#include "ltb/vlk/buffer_utils.hpp"
#include "ltb/vlk/device_memory_utils.hpp"

// standard
#include <array>
#include <cstring>
#include <ranges>
#include <span>

namespace ltb::ems
{
namespace
{

auto copy_into(
    vlk::objs::VulkanBuffer const& buffer,
    GpuScene::Range const          range,
    auto const&                    data
) -> void
{
    auto const bytes = std::as_bytes( std::span{ data } );
    std::memcpy(
        buffer.mapped_data( ) + buffer.layout( ).ranges[ range ].offset,
        bytes.data( ),
        bytes.size( )
    );
}

/// \brief The packed arrays, where the hit shader and the acceleration structure builds
///        can read them.
auto create_scene_buffer( vlk::objs::VulkanGpu const& gpu, PackedScene const& packed )
    -> utils::Result< vlk::objs::VulkanBuffer >
{
    // Each range is bound with its own descriptor offset, which must be aligned.
    auto const alignment
        = gpu.physical_device( ).properties( ).limits.minStorageBufferOffsetAlignment;

    auto layout = vlk::MemoryLayout{ };
    vlk::append_memory_size( layout, { std::span{ packed.positions }.size_bytes( ), alignment } );
    vlk::append_memory_size( layout, { std::span{ packed.indices }.size_bytes( ), alignment } );
    vlk::append_memory_size( layout, { std::span{ packed.instances }.size_bytes( ), alignment } );
    vlk::append_memory_size( layout, { std::span{ packed.materials }.size_bytes( ), alignment } );
    vlk::append_memory_size( layout, { std::span{ packed.spectra }.size_bytes( ), alignment } );
    vlk::append_memory_size( layout, { sizeof( LightingRecord ), alignment } );
    vlk::append_memory_size( layout, { std::span{ packed.emitters }.size_bytes( ), alignment } );

    LTB_CHECK(
        auto buffer,
        vlk::objs::VulkanBuffer::create(
            gpu,
            {
                .layout = std::move( layout ),
                .buffer_usage
                = vk::BufferUsageFlagBits::eStorageBuffer
                | vk::BufferUsageFlagBits::eShaderDeviceAddress
                | vk::BufferUsageFlagBits::eAccelerationStructureBuildInputReadOnlyKHR,
                .memory_properties = vk::MemoryPropertyFlagBits::eHostVisible
                                   | vk::MemoryPropertyFlagBits::eHostCoherent,
                .store_mapped_value = true,
            }
        )
    );

    copy_into( buffer, GpuScene::Positions, packed.positions );
    copy_into( buffer, GpuScene::Indices, packed.indices );
    copy_into( buffer, GpuScene::Instances, packed.instances );
    copy_into( buffer, GpuScene::Materials, packed.materials );
    copy_into( buffer, GpuScene::Spectra, packed.spectra );
    copy_into( buffer, GpuScene::LightingRange, std::array{ packed.lighting } );
    copy_into( buffer, GpuScene::Emitters, packed.emitters );

    return buffer;
}

/// \brief Describes one packed mesh to the acceleration structure build.
struct ToTriangleGeometry
{
    vk::DeviceAddress positions;
    vk::DeviceAddress indices;

    auto operator( )( MeshRange const& mesh ) const -> vlk::TriangleGeometry
    {
        return {
            .vertices       = positions + ( mesh.base_vertex * sizeof( glm::vec3 ) ),
            .vertex_stride  = sizeof( glm::vec3 ),
            .vertex_count   = mesh.vertex_count,
            .indices        = indices + ( mesh.first_index * sizeof( uint32 ) ),
            .triangle_count = mesh.triangle_count,
        };
    }
};

} // namespace

GpuScene::GpuScene(
    vlk::objs::VulkanBuffer                   buffer,
    std::vector< vlk::AccelerationStructure > bottom_levels,
    vlk::AccelerationStructure                top_level
)
    : buffer_( std::move( buffer ) )
    , bottom_levels_( std::move( bottom_levels ) )
    , top_level_( std::move( top_level ) )
{
}

auto GpuScene::create(
    vlk::objs::VulkanGpu const&   gpu,
    vlk::CommandPool const&       command_pool,
    vk::Queue const               queue,
    Scene const&                  scene,
    ColorMatchingFunctions const& cmfs
) -> utils::Result< GpuScene >
{
    LTB_CHECK( validate_scene( scene ) );
    LTB_CHECK( auto const functions, vlk::RayTracingFunctions::create( gpu.device( ) ) );

    auto const packed = pack_scene( scene, cmfs.x_bar, cmfs.y_bar, cmfs.z_bar );
    LTB_CHECK( auto buffer, create_scene_buffer( gpu, packed ) );

    auto const  address     = vlk::buffer_device_address( gpu.device( ), buffer.buffer( ) );
    auto const& ranges      = buffer.layout( ).ranges;
    auto const  to_geometry = ToTriangleGeometry{
         .positions = address + ranges[ Positions ].offset,
         .indices   = address + ranges[ Indices ].offset,
    };

    auto bottom_levels = std::vector< vlk::AccelerationStructure >{ };
    for ( auto const& mesh : packed.meshes )
    {
        LTB_CHECK(
            auto bottom_level,
            vlk::AccelerationStructure::
                create_bottom_level( gpu, functions, command_pool, queue, to_geometry( mesh ) )
        );
        bottom_levels.push_back( std::move( bottom_level ) );
    }

    // The custom index is the instance's index, which the hit shader looks up.
    auto instances = std::vector< vk::AccelerationStructureInstanceKHR >{ };
    for ( auto const [ index, instance ] : std::views::enumerate( scene.instances ) )
    {
        instances.push_back(
            vlk::make_instance(
                bottom_levels[ instance.mesh ],
                instance.world_from_object,
                static_cast< uint32 >( index )
            )
        );
    }
    LTB_CHECK(
        auto top_level,
        vlk::AccelerationStructure::
            create_top_level( gpu, functions, command_pool, queue, instances )
    );

    return GpuScene{ std::move( buffer ), std::move( bottom_levels ), std::move( top_level ) };
}

auto GpuScene::top_level( ) const -> vlk::AccelerationStructure const&
{
    return top_level_;
}

auto GpuScene::buffer_info( Range const range ) const -> vk::DescriptorBufferInfo
{
    auto const& memory_range = buffer_.layout( ).ranges[ range ];
    return vk::DescriptorBufferInfo{ }
        .setBuffer( buffer_.buffer( ).get( ) )
        .setOffset( memory_range.offset )
        .setRange( memory_range.size );
}

} // namespace ltb::ems
