// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/renderer.hpp"

// project
#include "ltb/ems/gpu_commands.hpp"
#include "ltb/ems/ltb_ems_config.hpp"
#include "ltb/ems/test_scene.hpp"
#include "ltb/rt/ray_tracing_functions.hpp"
#include "ltb/vlk/buffer_utils.hpp"
#include "ltb/vlk/device_memory_utils.hpp"

// standard
#include <array>
#include <cstring>

namespace ltb::ems
{
namespace
{

/// \brief The bindings of `scene.rgen` and `scene.rchit`.
enum Binding : uint32
{
    SceneBinding     = 0U,
    TargetBinding    = 1U,
    PositionsBinding = 2U,
    IndicesBinding   = 3U,
};

constexpr auto bytes_per_pixel = vk::DeviceSize{ 4U };

/// \brief The mesh's positions followed by its indices, where the hit shader and the
///        acceleration structure build can read them.
auto create_mesh_buffer( vlk::objs::VulkanGpu const& gpu, TriangleMesh const& mesh )
    -> utils::Result< vlk::objs::VulkanBuffer >
{
    // Each range is bound to the hit shader with its own descriptor offset, which must
    // be aligned.
    auto const alignment
        = gpu.physical_device( ).properties( ).limits.minStorageBufferOffsetAlignment;

    auto const positions_size = mesh.positions.size( ) * sizeof( glm::vec3 );
    auto const indices_size   = mesh.indices.size( ) * sizeof( uint32 );

    auto layout = vlk::MemoryLayout{ };
    vlk::append_memory_size( layout, { positions_size, alignment } );
    vlk::append_memory_size( layout, { indices_size, alignment } );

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

    auto const& ranges = buffer.layout( ).ranges;
    std::memcpy(
        buffer.mapped_data( ) + ranges[ 0 ].offset,
        mesh.positions.data( ),
        positions_size
    );
    std::memcpy( buffer.mapped_data( ) + ranges[ 1 ].offset, mesh.indices.data( ), indices_size );

    return buffer;
}

/// \brief Describes the mesh `create_mesh_buffer` made to the acceleration structure build.
auto mesh_geometry(
    vlk::objs::VulkanGpu const&    gpu,
    vlk::objs::VulkanBuffer const& buffer,
    TriangleMesh const&            mesh
) -> vlk::TriangleGeometry
{
    auto const  address = vlk::buffer_device_address( gpu.device( ), buffer.buffer( ) );
    auto const& ranges  = buffer.layout( ).ranges;

    return {
        .vertices       = address + ranges[ 0 ].offset,
        .vertex_stride  = sizeof( glm::vec3 ),
        .vertex_count   = static_cast< uint32 >( mesh.positions.size( ) ),
        .indices        = address + ranges[ 1 ].offset,
        .triangle_count = static_cast< uint32 >( mesh.indices.size( ) / 3U ),
    };
}

auto create_pipeline( vlk::objs::VulkanGpu const& gpu, vlk::RayTracingFunctions const& functions )
    -> utils::Result< vlk::RayTracingPipeline >
{
    auto const spirv_dir = config::spirv_dir_path( );

    auto const binding =
        []( uint32 const index, vk::DescriptorType const type, vk::ShaderStageFlags const stages ) {
            return vk::DescriptorSetLayoutBinding{ }
                .setBinding( index )
                .setDescriptorType( type )
                .setDescriptorCount( 1U )
                .setStageFlags( stages );
        };

    using enum vk::DescriptorType;
    using enum vk::ShaderStageFlagBits;

    return vlk::RayTracingPipeline::create(
        gpu,
        functions,
        {
            .ray_generation = { .spirv_file = spirv_dir / "scene.rgen.spv" },
            // In the order `scene.rgen` refers to them.
            .miss = {
                { .spirv_file = spirv_dir / "scene.rmiss.spv" },
                { .spirv_file = spirv_dir / "shadow.rmiss.spv" },
            },
            .closest_hit = { { .spirv_file = spirv_dir / "scene.rchit.spv" } },
            .uniform_bindings = {
                binding( SceneBinding, eAccelerationStructureKHR, eRaygenKHR ),
                binding( TargetBinding, eStorageImage, eRaygenKHR ),
                binding( PositionsBinding, eStorageBuffer, eClosestHitKHR ),
                binding( IndicesBinding, eStorageBuffer, eClosestHitKHR ),
            },
            .uniform_push_constants = {
                vk::PushConstantRange{ }
                    .setStageFlags( eRaygenKHR )
                    .setSize( sizeof( TraceConstants ) ),
            },
        }
    );
}

/// \brief Points the pipeline at the scene and at the mesh every instance in it uses.
///        These never change, unlike the target (see `Renderer::use_target`).
auto write_scene_descriptors(
    vlk::objs::VulkanGpu const&       gpu,
    vlk::RayTracingPipeline const&    pipeline,
    vlk::AccelerationStructure const& scene,
    vlk::objs::VulkanBuffer const&    mesh
) -> void
{
    auto const scene_info
        = vk::WriteDescriptorSetAccelerationStructureKHR{ }.setAccelerationStructures(
            scene.get( )
        );

    auto const& ranges         = mesh.layout( ).ranges;
    auto const  positions_info = vk::DescriptorBufferInfo{ }
                                    .setBuffer( mesh.buffer( ).get( ) )
                                    .setOffset( ranges[ 0 ].offset )
                                    .setRange( ranges[ 0 ].size );
    auto const indices_info = vk::DescriptorBufferInfo{ }
                                  .setBuffer( mesh.buffer( ).get( ) )
                                  .setOffset( ranges[ 1 ].offset )
                                  .setRange( ranges[ 1 ].size );

    auto const set    = pipeline.descriptor_set( );
    auto const writes = std::array{
        // The acceleration structure is passed in an extension struct, so its count is
        // set by hand.
        vk::WriteDescriptorSet{ }
            .setDstSet( set )
            .setDstBinding( SceneBinding )
            .setDescriptorType( vk::DescriptorType::eAccelerationStructureKHR )
            .setDescriptorCount( 1U )
            .setPNext( &scene_info ),
        vk::WriteDescriptorSet{ }
            .setDstSet( set )
            .setDstBinding( PositionsBinding )
            .setDescriptorType( vk::DescriptorType::eStorageBuffer )
            .setBufferInfo( positions_info ),
        vk::WriteDescriptorSet{ }
            .setDstSet( set )
            .setDstBinding( IndicesBinding )
            .setDescriptorType( vk::DescriptorType::eStorageBuffer )
            .setBufferInfo( indices_info ),
    };
    gpu.device( ).get( ).updateDescriptorSets( writes, { } );
}

/// \brief A barrier for the whole of `image`.
auto target_barrier(
    vk::Image const       image,
    vk::ImageLayout const old_layout,
    vk::AccessFlags const src_access,
    vk::AccessFlags const dst_access
) -> vk::ImageMemoryBarrier
{
    return vk::ImageMemoryBarrier{ }
        .setSrcAccessMask( src_access )
        .setDstAccessMask( dst_access )
        .setOldLayout( old_layout )
        .setNewLayout( Renderer::target_layout )
        .setSrcQueueFamilyIndex( vk::QueueFamilyIgnored )
        .setDstQueueFamilyIndex( vk::QueueFamilyIgnored )
        .setImage( image )
        .setSubresourceRange( { vk::ImageAspectFlagBits::eColor, 0U, 1U, 0U, 1U } );
}

} // namespace

Renderer::Renderer(
    vlk::objs::VulkanBuffer    mesh,
    vlk::AccelerationStructure mesh_structure,
    vlk::AccelerationStructure scene,
    vlk::RayTracingPipeline    pipeline,
    Target                     target
)
    : mesh_( std::move( mesh ) )
    , mesh_structure_( std::move( mesh_structure ) )
    , scene_( std::move( scene ) )
    , pipeline_( std::move( pipeline ) )
    , target_( std::move( target ) )
{
}

auto Renderer::create(
    vlk::objs::VulkanGpu const& gpu,
    vlk::CommandPool const&     command_pool,
    vk::Queue const             queue,
    glm::uvec2 const            size
) -> utils::Result< Renderer >
{
    LTB_CHECK( auto const functions, vlk::RayTracingFunctions::create( gpu.device( ) ) );

    auto const box = unit_box_mesh( );
    LTB_CHECK( auto mesh, create_mesh_buffer( gpu, box ) );
    LTB_CHECK(
        auto mesh_structure,
        vlk::AccelerationStructure::create_bottom_level(
            gpu,
            functions,
            command_pool,
            queue,
            mesh_geometry( gpu, mesh, box )
        )
    );

    auto       instances  = std::vector< vk::AccelerationStructureInstanceKHR >{ };
    auto const transforms = test_scene_transforms( );
    for ( auto index = 0U; index < transforms.size( ); ++index )
    {
        // The index tells the hit shader which surface to use.
        instances.push_back( vlk::make_instance( mesh_structure, transforms[ index ], index ) );
    }
    LTB_CHECK(
        auto scene,
        vlk::AccelerationStructure::
            create_top_level( gpu, functions, command_pool, queue, instances )
    );

    LTB_CHECK( auto pipeline, create_pipeline( gpu, functions ) );
    write_scene_descriptors( gpu, pipeline, scene, mesh );

    LTB_CHECK( auto target, create_target( gpu, command_pool, queue, size ) );
    use_target( gpu, pipeline, target );

    return Renderer{
        std::move( mesh ),
        std::move( mesh_structure ),
        std::move( scene ),
        std::move( pipeline ),
        std::move( target ),
    };
}

auto Renderer::resize(
    vlk::objs::VulkanGpu const& gpu,
    vlk::CommandPool const&     command_pool,
    vk::Queue const             queue,
    glm::uvec2 const            size
) -> utils::Result< void >
{
    if ( size == target_.size )
    {
        return utils::success( );
    }

    // Created before the old one is replaced, so a failure leaves the old one in use.
    LTB_CHECK( auto target, create_target( gpu, command_pool, queue, size ) );
    use_target( gpu, pipeline_, target );
    target_ = std::move( target );

    return utils::success( );
}

auto Renderer::record_trace(
    vk::CommandBuffer const& commands,
    TraceConstants const&    constants
) const -> void
{
    // Whatever read the last image (a display pass or a copy back to the host) has to finish
    // before it is overwritten.
    commands.pipelineBarrier(
        vk::PipelineStageFlagBits::eFragmentShader | vk::PipelineStageFlagBits::eTransfer,
        vk::PipelineStageFlagBits::eRayTracingShaderKHR,
        { },
        { },
        { },
        target_barrier(
            target_.image.image( ).get( ),
            target_layout,
            vk::AccessFlagBits::eShaderRead | vk::AccessFlagBits::eTransferRead,
            vk::AccessFlagBits::eShaderWrite
        )
    );

    pipeline_.bind( commands );
    commands.pushConstants(
        pipeline_.pipeline_layout( ).get( ),
        vk::ShaderStageFlagBits::eRaygenKHR,
        0U,
        sizeof( constants ),
        &constants
    );
    pipeline_.trace_rays( commands, vk::Extent2D{ target_.size.x, target_.size.y } );
}

auto Renderer::record_trace_finished(
    vk::CommandBuffer const&     commands,
    vk::PipelineStageFlags const dst_stage,
    vk::AccessFlags const        dst_access
) const -> void
{
    commands.pipelineBarrier(
        vk::PipelineStageFlagBits::eRayTracingShaderKHR,
        dst_stage,
        { },
        { },
        { },
        target_barrier(
            target_.image.image( ).get( ),
            target_layout,
            vk::AccessFlagBits::eShaderWrite,
            dst_access
        )
    );
}

auto Renderer::trace_and_read_pixels(
    vlk::objs::VulkanGpu const& gpu,
    vlk::CommandPool const&     command_pool,
    vk::Queue const             queue,
    TraceConstants const&       constants
) const -> utils::Result< std::vector< uint8 > >
{
    auto const byte_count = vk::DeviceSize{ target_.size.x } * target_.size.y * bytes_per_pixel;

    LTB_CHECK(
        auto const pixel_buffer,
        create_mapped_buffer( gpu, byte_count, vk::BufferUsageFlagBits::eTransferDst )
    );

    LTB_CHECK( run_commands( gpu, command_pool, queue, [ & ]( vk::CommandBuffer const& commands ) {
        this->record_trace( commands, constants );
        this->record_trace_finished(
            commands,
            vk::PipelineStageFlagBits::eTransfer,
            vk::AccessFlagBits::eTransferRead
        );

        // The general layout can be copied from directly.
        commands.copyImageToBuffer(
            target_.image.image( ).get( ),
            target_layout,
            pixel_buffer.buffer( ).get( ),
            vk::BufferImageCopy{ }
                .setImageSubresource( { vk::ImageAspectFlagBits::eColor, 0U, 0U, 1U } )
                .setImageExtent( { target_.size.x, target_.size.y, 1U } )
        );

        // Makes the copy visible to the host once the commands finish.
        commands.pipelineBarrier(
            vk::PipelineStageFlagBits::eTransfer,
            vk::PipelineStageFlagBits::eHost,
            { },
            vk::MemoryBarrier{ }
                .setSrcAccessMask( vk::AccessFlagBits::eTransferWrite )
                .setDstAccessMask( vk::AccessFlagBits::eHostRead ),
            { },
            { }
        );
        return utils::success( );
    } ) );

    auto pixels = std::vector< uint8 >( byte_count );
    std::memcpy( pixels.data( ), pixel_buffer.mapped_data( ), pixels.size( ) );
    return pixels;
}

auto Renderer::size( ) const -> glm::uvec2
{
    return target_.size;
}

auto Renderer::target_view( ) const -> vk::ImageView
{
    return target_.view.get( );
}

auto Renderer::create_target(
    vlk::objs::VulkanGpu const& gpu,
    vlk::CommandPool const&     command_pool,
    vk::Queue const             queue,
    glm::uvec2 const            size
) -> utils::Result< Target >
{
    LTB_CHECK_VALID( ( size.x > 0U ) && ( size.y > 0U ) );

    LTB_CHECK(
        auto image,
        vlk::objs::VulkanImage::create(
            gpu,
            {
                .image = {
                    .extent = { size.x, size.y, 1U },
                    .format = target_format,
                    .usage  = vk::ImageUsageFlagBits::eStorage
                            | vk::ImageUsageFlagBits::eSampled
                            | vk::ImageUsageFlagBits::eTransferSrc,
                },
                .memory_properties = vk::MemoryPropertyFlagBits::eDeviceLocal,
            }
        )
    );
    LTB_CHECK(
        auto view,
        vlk::ImageView::
            create( gpu.device( ), { .image = image.image( ).get( ), .format = target_format } )
    );

    // Moved into the layout it keeps from here on.
    LTB_CHECK( run_commands( gpu, command_pool, queue, [ & ]( vk::CommandBuffer const& commands ) {
        commands.pipelineBarrier(
            vk::PipelineStageFlagBits::eTopOfPipe,
            vk::PipelineStageFlagBits::eRayTracingShaderKHR,
            { },
            { },
            { },
            target_barrier(
                image.image( ).get( ),
                vk::ImageLayout::eUndefined,
                { },
                vk::AccessFlagBits::eShaderWrite
            )
        );
        return utils::success( );
    } ) );

    return Target{ size, std::move( image ), std::move( view ) };
}

auto Renderer::use_target(
    vlk::objs::VulkanGpu const&    gpu,
    vlk::RayTracingPipeline const& pipeline,
    Target const&                  target
) -> void
{
    auto const image_info = vk::DescriptorImageInfo{ }
                                .setImageView( target.view.get( ) )
                                .setImageLayout( target_layout );

    gpu.device( ).get( ).updateDescriptorSets(
        vk::WriteDescriptorSet{ }
            .setDstSet( pipeline.descriptor_set( ) )
            .setDstBinding( TargetBinding )
            .setDescriptorType( vk::DescriptorType::eStorageImage )
            .setImageInfo( image_info ),
        { }
    );
}

} // namespace ltb::ems
