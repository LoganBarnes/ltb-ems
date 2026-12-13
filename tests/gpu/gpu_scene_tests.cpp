// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/gpu_scene.hpp"

// project
#include "ray_tracing_gpu_fixture.hpp"
#include "ltb/ems/test_scene.hpp"

namespace ltb::ems
{
namespace
{

using GpuSceneTest = RayTracingGpuTest;

TEST_F( GpuSceneTest, UploadsEveryArray )
{
    auto scene = test_scene( );

    // A second mesh, so the meshes are packed one after another.
    scene.meshes.push_back( unit_box_mesh( ) );
    scene.instances.push_back( { .mesh = 1U, .material = 2U } );

    auto const gpu_scene = GpuScene::create( gpu( ), command_pool( ), queue( ), scene );
    ASSERT_TRUE( gpu_scene.has_value( ) ) << gpu_scene.error( ).error_message( );

    auto const packed = pack_scene( scene );
    EXPECT_EQ(
        gpu_scene->buffer_info( GpuScene::Positions ).range,
        packed.positions.size( ) * sizeof( glm::vec3 )
    );
    EXPECT_EQ(
        gpu_scene->buffer_info( GpuScene::Indices ).range,
        packed.indices.size( ) * sizeof( uint32 )
    );
    EXPECT_EQ(
        gpu_scene->buffer_info( GpuScene::Instances ).range,
        packed.instances.size( ) * sizeof( InstanceRecord )
    );
    EXPECT_EQ(
        gpu_scene->buffer_info( GpuScene::Materials ).range,
        packed.materials.size( ) * sizeof( MaterialRecord )
    );

    auto const alignment
        = gpu( ).physical_device( ).properties( ).limits.minStorageBufferOffsetAlignment;
    for ( auto const range :
          { GpuScene::Positions, GpuScene::Indices, GpuScene::Instances, GpuScene::Materials } )
    {
        EXPECT_EQ( gpu_scene->buffer_info( range ).offset % alignment, 0U ) << "range " << range;
    }
    EXPECT_NE( gpu_scene->top_level( ).device_address( ), 0U );
}

TEST_F( GpuSceneTest, RejectsAnInvalidScene )
{
    auto scene                    = test_scene( );
    scene.instances[ 0 ].material = 99U;

    auto const gpu_scene = GpuScene::create( gpu( ), command_pool( ), queue( ), scene );
    ASSERT_FALSE( gpu_scene.has_value( ) );
    EXPECT_NE( gpu_scene.error( ).error_message( ).find( "uses material 99" ), std::string::npos )
        << gpu_scene.error( ).error_message( );
}

} // namespace
} // namespace ltb::ems
