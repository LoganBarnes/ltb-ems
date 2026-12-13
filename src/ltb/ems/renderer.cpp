// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/renderer.hpp"

// project
#include "ltb/ems/gpu_commands.hpp"
#include "ltb/ems/ltb_ems_config.hpp"
#include "ltb/rt/ray_tracing_functions.hpp"

// standard
#include <algorithm>
#include <array>
#include <cstring>

namespace ltb::ems
{
namespace
{

/// \brief The bindings of `scene.rgen` and `scene.rchit`.
enum Binding : uint32
{
    SceneBinding        = 0U,
    AccumulationBinding = 1U,
    DisplayBinding      = 2U,
    PositionsBinding    = 3U,
    IndicesBinding      = 4U,
    InstancesBinding    = 5U,
    MaterialsBinding    = 6U,
    SpectraBinding      = 7U,
    LightingBinding     = 8U,
    EmittersBinding     = 9U,
    SurroundingsBinding = 10U,
};

constexpr auto display_bytes_per_pixel = vk::DeviceSize{ 4U };

/// \brief Traces are split over several submissions so a large image with many samples
///        doesn't keep the GPU busy long enough for the driver to reset it.
constexpr auto max_traces_per_submit = 32U;

constexpr auto whole_color_image
    = vk::ImageSubresourceRange{ vk::ImageAspectFlagBits::eColor, 0U, 1U, 0U, 1U };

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
                binding( AccumulationBinding, eStorageImage, eRaygenKHR ),
                binding( DisplayBinding, eStorageImage, eRaygenKHR ),
                binding( PositionsBinding, eStorageBuffer, eClosestHitKHR ),
                binding( IndicesBinding, eStorageBuffer, eClosestHitKHR ),
                binding( InstancesBinding, eStorageBuffer, eClosestHitKHR ),
                binding( MaterialsBinding, eStorageBuffer, eRaygenKHR ),
                binding( SpectraBinding, eStorageBuffer, eRaygenKHR ),
                binding( LightingBinding, eStorageBuffer, eRaygenKHR ),
                binding( EmittersBinding, eStorageBuffer, eRaygenKHR ),
                binding( SurroundingsBinding, eStorageImage, eRaygenKHR ),
            },
            .uniform_push_constants = {
                vk::PushConstantRange{ }
                    .setStageFlags( eRaygenKHR )
                    .setSize( sizeof( TraceConstants ) ),
            },
        }
    );
}

auto storage_buffer_write(
    vk::DescriptorSet const         set,
    uint32 const                    binding,
    vk::DescriptorBufferInfo const& info
) -> vk::WriteDescriptorSet
{
    return vk::WriteDescriptorSet{ }
        .setDstSet( set )
        .setDstBinding( binding )
        .setDescriptorType( vk::DescriptorType::eStorageBuffer )
        .setBufferInfo( info );
}

/// \brief Points the pipeline at the scene. This never changes, unlike the images (see
///        `Renderer::use_targets`).
auto write_scene_descriptors(
    vlk::objs::VulkanGpu const&    gpu,
    vlk::RayTracingPipeline const& pipeline,
    GpuScene const&                scene
) -> void
{
    auto const scene_info
        = vk::WriteDescriptorSetAccelerationStructureKHR{ }.setAccelerationStructures(
            scene.top_level( ).get( )
        );

    auto const positions_info = scene.buffer_info( GpuScene::Positions );
    auto const indices_info   = scene.buffer_info( GpuScene::Indices );
    auto const instances_info = scene.buffer_info( GpuScene::Instances );
    auto const materials_info = scene.buffer_info( GpuScene::Materials );
    auto const spectra_info   = scene.buffer_info( GpuScene::Spectra );
    auto const lighting_info  = scene.buffer_info( GpuScene::LightingRange );
    auto const emitters_info  = scene.buffer_info( GpuScene::Emitters );

    auto const set = pipeline.descriptor_set( );

    auto const writes = std::array{
        // The acceleration structure is passed in an extension struct, so its count is
        // set by hand.
        vk::WriteDescriptorSet{ }
            .setDstSet( set )
            .setDstBinding( SceneBinding )
            .setDescriptorType( vk::DescriptorType::eAccelerationStructureKHR )
            .setDescriptorCount( 1U )
            .setPNext( &scene_info ),
        storage_buffer_write( set, PositionsBinding, positions_info ),
        storage_buffer_write( set, IndicesBinding, indices_info ),
        storage_buffer_write( set, InstancesBinding, instances_info ),
        storage_buffer_write( set, MaterialsBinding, materials_info ),
        storage_buffer_write( set, SpectraBinding, spectra_info ),
        storage_buffer_write( set, LightingBinding, lighting_info ),
        storage_buffer_write( set, EmittersBinding, emitters_info ),
    };
    gpu.device( ).get( ).updateDescriptorSets( writes, { } );
}

/// \brief A barrier for the whole of `image`, which ends up in `Renderer::image_layout`.
auto image_barrier(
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
        .setNewLayout( Renderer::image_layout )
        .setSrcQueueFamilyIndex( vk::QueueFamilyIgnored )
        .setDstQueueFamilyIndex( vk::QueueFamilyIgnored )
        .setImage( image )
        .setSubresourceRange( whole_color_image );
}

auto create_image(
    vlk::objs::VulkanGpu const& gpu,
    glm::uvec2 const            size,
    vk::Format const            format,
    vk::ImageUsageFlags const   usage
) -> utils::Result< std::pair< vlk::objs::VulkanImage, vlk::ImageView > >
{
    LTB_CHECK(
        auto image,
        vlk::objs::VulkanImage::create(
            gpu,
            {
                .image = { .extent = { size.x, size.y, 1U }, .format = format, .usage = usage },
                .memory_properties = vk::MemoryPropertyFlagBits::eDeviceLocal,
            }
        )
    );
    LTB_CHECK(
        auto view,
        vlk::ImageView::
            create( gpu.device( ), { .image = image.image( ).get( ), .format = format } )
    );
    return std::pair{ std::move( image ), std::move( view ) };
}

/// \brief Moves new images into the layout they keep from then on.
struct RecordInitialLayouts
{
    vk::Image accumulation;
    vk::Image display;
    vk::Image surroundings;

    auto operator( )( vk::CommandBuffer const& commands ) const -> utils::Result< void >
    {
        auto const write = vk::AccessFlagBits::eShaderWrite;
        commands.pipelineBarrier(
            vk::PipelineStageFlagBits::eTopOfPipe,
            vk::PipelineStageFlagBits::eRayTracingShaderKHR,
            { },
            { },
            { },
            {
                image_barrier( accumulation, vk::ImageLayout::eUndefined, { }, write ),
                image_barrier( display, vk::ImageLayout::eUndefined, { }, write ),
                image_barrier( surroundings, vk::ImageLayout::eUndefined, { }, write ),
            }
        );
        return utils::success( );
    }
};

/// \brief Records `count` traces with the same settings.
struct RecordTraces
{
    Renderer&             renderer;
    RenderSettings const& settings;
    uint32                count;

    auto operator( )( vk::CommandBuffer const& commands ) const -> utils::Result< void >
    {
        for ( auto trace = 0U; trace < count; ++trace )
        {
            renderer.record_trace( commands, settings );
        }
        return utils::success( );
    }
};

/// \brief Copies the display image into a host-visible buffer.
struct RecordReadBack
{
    Renderer const& renderer;
    vk::Image       display;
    vk::Buffer      pixel_buffer;

    auto operator( )( vk::CommandBuffer const& commands ) const -> utils::Result< void >
    {
        renderer.record_trace_finished(
            commands,
            vk::PipelineStageFlagBits::eTransfer,
            vk::AccessFlagBits::eTransferRead
        );

        auto const size = renderer.size( );

        // The general layout can be copied from directly.
        commands.copyImageToBuffer(
            display,
            Renderer::image_layout,
            pixel_buffer,
            vk::BufferImageCopy{ }
                .setImageSubresource( { vk::ImageAspectFlagBits::eColor, 0U, 0U, 1U } )
                .setImageExtent( { size.x, size.y, 1U } )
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
    }
};

/// \brief Copies the accumulation image into a host-visible buffer.
struct RecordAccumulationReadBack
{
    glm::uvec2 size;
    vk::Image  accumulation;
    vk::Buffer buffer;

    auto operator( )( vk::CommandBuffer const& commands ) const -> utils::Result< void >
    {
        commands.pipelineBarrier(
            vk::PipelineStageFlagBits::eRayTracingShaderKHR,
            vk::PipelineStageFlagBits::eTransfer,
            { },
            { },
            { },
            image_barrier(
                accumulation,
                Renderer::image_layout,
                vk::AccessFlagBits::eShaderWrite,
                vk::AccessFlagBits::eTransferRead
            )
        );
        commands.copyImageToBuffer(
            accumulation,
            Renderer::image_layout,
            buffer,
            vk::BufferImageCopy{ }
                .setImageSubresource( { vk::ImageAspectFlagBits::eColor, 0U, 0U, 1U } )
                .setImageExtent( { size.x, size.y, 1U } )
        );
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
    }
};

} // namespace

Renderer::Renderer( GpuScene scene, vlk::RayTracingPipeline pipeline, Targets targets )
    : scene_( std::move( scene ) )
    , pipeline_( std::move( pipeline ) )
    , targets_( std::move( targets ) )
{
}

auto Renderer::create(
    vlk::objs::VulkanGpu const& gpu,
    vlk::CommandPool const&     command_pool,
    vk::Queue const             queue,
    Scene const&                scene,
    Sensor const&               sensor,
    glm::uvec2 const            size
) -> utils::Result< Renderer >
{
    LTB_CHECK( auto const functions, vlk::RayTracingFunctions::create( gpu.device( ) ) );
    LTB_CHECK( auto gpu_scene, GpuScene::create( gpu, command_pool, queue, scene, sensor ) );

    LTB_CHECK( auto pipeline, create_pipeline( gpu, functions ) );
    write_scene_descriptors( gpu, pipeline, gpu_scene );

    LTB_CHECK( auto targets, create_targets( gpu, command_pool, queue, size ) );
    use_targets( gpu, pipeline, targets );

    return Renderer{ std::move( gpu_scene ), std::move( pipeline ), std::move( targets ) };
}

auto Renderer::resize(
    vlk::objs::VulkanGpu const& gpu,
    vlk::CommandPool const&     command_pool,
    vk::Queue const             queue,
    glm::uvec2 const            size
) -> utils::Result< void >
{
    if ( size == targets_.size )
    {
        return utils::success( );
    }

    // Created before the old ones are replaced, so a failure leaves the old ones in use.
    LTB_CHECK( auto targets, create_targets( gpu, command_pool, queue, size ) );
    use_targets( gpu, pipeline_, targets );
    targets_      = std::move( targets );
    sample_count_ = 0U;

    return utils::success( );
}

auto Renderer::record_trace( vk::CommandBuffer const& commands, RenderSettings const& settings )
    -> void
{
    this->use_settings( settings );

    // The last trace has to finish with the accumulation image, and whatever read the last
    // display image (a display pass or a copy back to the host) has to finish with it.
    using Stage = vk::PipelineStageFlagBits;
    using enum vk::AccessFlagBits;
    commands.pipelineBarrier(
        Stage::eRayTracingShaderKHR | Stage::eFragmentShader | Stage::eTransfer,
        Stage::eRayTracingShaderKHR,
        { },
        { },
        { },
        {
            image_barrier(
                targets_.accumulation.image.image( ).get( ),
                image_layout,
                eShaderWrite,
                eShaderRead | eShaderWrite
            ),
            image_barrier(
                targets_.display.image.image( ).get( ),
                image_layout,
                eShaderRead | eTransferRead,
                eShaderWrite
            ),
            image_barrier(
                targets_.surroundings.image.image( ).get( ),
                image_layout,
                eShaderWrite,
                eShaderRead | eShaderWrite
            ),
        }
    );

    auto const constants = make_trace_constants( settings_, targets_.size, sample_count_ );

    pipeline_.bind( commands );
    commands.pushConstants(
        pipeline_.pipeline_layout( ).get( ),
        vk::ShaderStageFlagBits::eRaygenKHR,
        0U,
        sizeof( constants ),
        &constants
    );
    pipeline_.trace_rays( commands, vk::Extent2D{ targets_.size.x, targets_.size.y } );

    ++sample_count_;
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
        image_barrier(
            targets_.display.image.image( ).get( ),
            image_layout,
            vk::AccessFlagBits::eShaderWrite,
            dst_access
        )
    );
}

auto Renderer::render_and_read_pixels(
    vlk::objs::VulkanGpu const& gpu,
    vlk::CommandPool const&     command_pool,
    vk::Queue const             queue,
    RenderSettings const&       settings,
    uint32 const                sample_count
) -> utils::Result< std::vector< uint8 > >
{
    LTB_CHECK_VALID( sample_count > 0U, "Render at least one sample per pixel" );

    this->use_settings( settings );

    while ( sample_count_ < sample_count )
    {
        auto const count = std::min( sample_count - sample_count_, max_traces_per_submit );
        LTB_CHECK(
            run_commands( gpu, command_pool, queue, RecordTraces{ *this, settings, count } )
        );
    }

    auto const byte_count
        = vk::DeviceSize{ targets_.size.x } * targets_.size.y * display_bytes_per_pixel;
    LTB_CHECK(
        auto const pixel_buffer,
        create_mapped_buffer( gpu, byte_count, vk::BufferUsageFlagBits::eTransferDst )
    );
    LTB_CHECK( run_commands(
        gpu,
        command_pool,
        queue,
        RecordReadBack{
            *this,
            targets_.display.image.image( ).get( ),
            pixel_buffer.buffer( ).get( )
        }
    ) );

    auto pixels = std::vector< uint8 >( byte_count );
    std::memcpy( pixels.data( ), pixel_buffer.mapped_data( ), pixels.size( ) );
    return pixels;
}

auto Renderer::use_settings( RenderSettings const& settings ) -> void
{
    if ( !same_samples( settings, settings_ ) )
    {
        sample_count_ = 0U;
    }
    settings_ = settings;
}

auto Renderer::sample_count( ) const -> uint32
{
    return sample_count_;
}

auto Renderer::settings( ) const -> RenderSettings const&
{
    return settings_;
}

auto Renderer::size( ) const -> glm::uvec2
{
    return targets_.size;
}

auto Renderer::display_view( ) const -> vk::ImageView
{
    return targets_.display.view.get( );
}

auto Renderer::create_targets(
    vlk::objs::VulkanGpu const& gpu,
    vlk::CommandPool const&     command_pool,
    vk::Queue const             queue,
    glm::uvec2 const            size
) -> utils::Result< Targets >
{
    if ( ( 0U == size.x ) || ( 0U == size.y ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "The render target must be at least 1x1 pixels, not {}x{}",
            size.x,
            size.y
        );
    }

    using enum vk::ImageUsageFlagBits;
    LTB_CHECK(
        auto accumulation,
        create_image( gpu, size, accumulation_format, eStorage | eTransferSrc )
    );
    LTB_CHECK(
        auto display,
        create_image( gpu, size, display_format, eStorage | eSampled | eTransferSrc )
    );
    LTB_CHECK(
        auto surroundings,
        create_image( gpu, size, accumulation_format, eStorage | eTransferSrc )
    );

    LTB_CHECK( run_commands(
        gpu,
        command_pool,
        queue,
        RecordInitialLayouts{
            accumulation.first.image( ).get( ),
            display.first.image( ).get( ),
            surroundings.first.image( ).get( ),
        }
    ) );

    return Targets{
        .size         = size,
        .accumulation = { std::move( accumulation.first ), std::move( accumulation.second ) },
        .display      = { std::move( display.first ), std::move( display.second ) },
        .surroundings = { std::move( surroundings.first ), std::move( surroundings.second ) },
    };
}

auto Renderer::use_targets(
    vlk::objs::VulkanGpu const&    gpu,
    vlk::RayTracingPipeline const& pipeline,
    Targets const&                 targets
) -> void
{
    auto const accumulation_info = vk::DescriptorImageInfo{ }
                                       .setImageView( targets.accumulation.view.get( ) )
                                       .setImageLayout( image_layout );
    auto const display_info = vk::DescriptorImageInfo{ }
                                  .setImageView( targets.display.view.get( ) )
                                  .setImageLayout( image_layout );
    auto const surroundings_info = vk::DescriptorImageInfo{ }
                                       .setImageView( targets.surroundings.view.get( ) )
                                       .setImageLayout( image_layout );

    auto const set = pipeline.descriptor_set( );
    gpu.device( ).get( ).updateDescriptorSets(
        {
            vk::WriteDescriptorSet{ }
                .setDstSet( set )
                .setDstBinding( AccumulationBinding )
                .setDescriptorType( vk::DescriptorType::eStorageImage )
                .setImageInfo( accumulation_info ),
            vk::WriteDescriptorSet{ }
                .setDstSet( set )
                .setDstBinding( DisplayBinding )
                .setDescriptorType( vk::DescriptorType::eStorageImage )
                .setImageInfo( display_info ),
            vk::WriteDescriptorSet{ }
                .setDstSet( set )
                .setDstBinding( SurroundingsBinding )
                .setDescriptorType( vk::DescriptorType::eStorageImage )
                .setImageInfo( surroundings_info ),
        },
        { }
    );
}

auto Renderer::read_accumulation(
    vlk::objs::VulkanGpu const& gpu,
    vlk::CommandPool const&     command_pool,
    vk::Queue const             queue
) const -> utils::Result< std::vector< glm::vec3 > >
{
    return read_averages( gpu, command_pool, queue, targets_.accumulation.image.image( ).get( ) );
}

auto Renderer::read_surroundings(
    vlk::objs::VulkanGpu const& gpu,
    vlk::CommandPool const&     command_pool,
    vk::Queue const             queue
) const -> utils::Result< std::vector< glm::vec3 > >
{
    return read_averages( gpu, command_pool, queue, targets_.surroundings.image.image( ).get( ) );
}

auto Renderer::read_averages(
    vlk::objs::VulkanGpu const& gpu,
    vlk::CommandPool const&     command_pool,
    vk::Queue const             queue,
    vk::Image const             image
) const -> utils::Result< std::vector< glm::vec3 > >
{
    auto const pixel_count = size_t{ targets_.size.x } * targets_.size.y;
    auto const byte_count  = vk::DeviceSize{ pixel_count * sizeof( glm::vec4 ) };
    LTB_CHECK(
        auto const buffer,
        create_mapped_buffer( gpu, byte_count, vk::BufferUsageFlagBits::eTransferDst )
    );
    LTB_CHECK( run_commands(
        gpu,
        command_pool,
        queue,
        RecordAccumulationReadBack{
            targets_.size,
            image,
            buffer.buffer( ).get( ),
        }
    ) );

    // Each pixel holds the sum of its samples and, in alpha, how many there are.
    auto sums = std::vector< glm::vec4 >( pixel_count );
    std::memcpy( sums.data( ), buffer.mapped_data( ), byte_count );
    auto averages = std::vector< glm::vec3 >( pixel_count );
    for ( auto index = 0UZ; index < pixel_count; ++index )
    {
        auto const& sum   = sums[ index ];
        averages[ index ] = sum.a > 0.0F ? glm::vec3( sum ) / sum.a : glm::vec3( 0.0F );
    }
    return averages;
}

} // namespace ltb::ems
