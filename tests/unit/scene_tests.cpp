// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/scene.hpp"

// external
#include <gtest/gtest.h>

namespace ltb::ems
{
namespace
{

auto triangle( ) -> TriangleMesh
{
    return {
        .positions = { { 0.0F, 0.0F, 0.0F }, { 1.0F, 0.0F, 0.0F }, { 0.0F, 1.0F, 0.0F } },
        .indices   = { 0U, 1U, 2U }
    };
}

auto quad( ) -> TriangleMesh
{
    return {
        .positions
        = { { 0.0F, 0.0F, 0.0F },
            { 1.0F, 0.0F, 0.0F },
            { 1.0F, 1.0F, 0.0F },
            { 0.0F, 1.0F, 0.0F } },
        .indices = { 0U, 1U, 2U, 0U, 2U, 3U },
    };
}

/// \brief Two meshes, two materials, and three instances that mix them.
auto two_mesh_scene( ) -> Scene
{
    return {
        .meshes    = { triangle( ), quad( ) },
        .materials = {
            { .name = "grey" },
            { .name = "mirror", .albedo = { 0.9F, 0.8F, 0.7F }, .reflectivity = 0.5F },
        },
        .instances = {
            { .mesh = 1U, .material = 0U },
            { .mesh = 0U, .material = 1U },
            { .mesh = 1U, .material = 1U },
        },
    };
}

auto error_of( Scene const& scene ) -> std::string
{
    auto const result = validate_scene( scene );
    return result ? std::string{ } : result.error( ).error_message( );
}

TEST( SceneTest, AcceptsAValidScene )
{
    EXPECT_EQ( error_of( two_mesh_scene( ) ), "" );
}

TEST( SceneTest, RejectsASceneWithNoInstances )
{
    auto scene = two_mesh_scene( );
    scene.instances.clear( );
    EXPECT_NE( error_of( scene ).find( "no instances" ), std::string::npos ) << error_of( scene );
}

TEST( SceneTest, RejectsAMissingMesh )
{
    auto scene                = two_mesh_scene( );
    scene.instances[ 2 ].mesh = 2U;
    EXPECT_NE( error_of( scene ).find( "Instance 2 uses mesh 2" ), std::string::npos )
        << error_of( scene );
}

TEST( SceneTest, RejectsAMissingMaterial )
{
    auto scene                    = two_mesh_scene( );
    scene.instances[ 1 ].material = 5U;
    EXPECT_NE( error_of( scene ).find( "Instance 1 uses material 5" ), std::string::npos )
        << error_of( scene );
}

TEST( SceneTest, RejectsAMeshWithAMissingVertex )
{
    auto scene                     = two_mesh_scene( );
    scene.meshes[ 0 ].indices[ 2 ] = 3U;
    EXPECT_NE( error_of( scene ).find( "Mesh 0 refers to vertex 3" ), std::string::npos )
        << error_of( scene );
}

TEST( SceneTest, RejectsAMeshWithAPartialTriangle )
{
    auto scene = two_mesh_scene( );
    scene.meshes[ 1 ].indices.pop_back( );
    EXPECT_NE( error_of( scene ).find( "Mesh 1 has 5 indices" ), std::string::npos )
        << error_of( scene );

    scene.meshes[ 1 ].indices.clear( );
    EXPECT_NE( error_of( scene ).find( "Mesh 1 has 0 indices" ), std::string::npos )
        << error_of( scene );
}

TEST( SceneTest, PacksMeshesOneAfterAnother )
{
    auto const packed = pack_scene( two_mesh_scene( ) );

    ASSERT_EQ( packed.meshes.size( ), 2U );
    EXPECT_EQ( packed.positions.size( ), 7U );
    EXPECT_EQ( packed.indices.size( ), 9U );

    EXPECT_EQ( packed.meshes[ 0 ].base_vertex, 0U );
    EXPECT_EQ( packed.meshes[ 0 ].vertex_count, 3U );
    EXPECT_EQ( packed.meshes[ 0 ].first_index, 0U );
    EXPECT_EQ( packed.meshes[ 0 ].triangle_count, 1U );

    EXPECT_EQ( packed.meshes[ 1 ].base_vertex, 3U );
    EXPECT_EQ( packed.meshes[ 1 ].vertex_count, 4U );
    EXPECT_EQ( packed.meshes[ 1 ].first_index, 3U );
    EXPECT_EQ( packed.meshes[ 1 ].triangle_count, 2U );

    // Indices stay relative to their own mesh.
    EXPECT_EQ( packed.indices[ 3 ], 0U );
    EXPECT_EQ( packed.positions[ 3 + 2 ], ( glm::vec3{ 1.0F, 1.0F, 0.0F } ) );
}

TEST( SceneTest, PacksAnInstanceRecordForEachInstance )
{
    auto const packed = pack_scene( two_mesh_scene( ) );

    ASSERT_EQ( packed.instances.size( ), 3U );

    EXPECT_EQ( packed.instances[ 0 ].base_vertex, 3U );
    EXPECT_EQ( packed.instances[ 0 ].first_index, 3U );
    EXPECT_EQ( packed.instances[ 0 ].material, 0U );

    EXPECT_EQ( packed.instances[ 1 ].base_vertex, 0U );
    EXPECT_EQ( packed.instances[ 1 ].first_index, 0U );
    EXPECT_EQ( packed.instances[ 1 ].material, 1U );

    EXPECT_EQ( packed.instances[ 2 ].base_vertex, 3U );
    EXPECT_EQ( packed.instances[ 2 ].material, 1U );
}

TEST( SceneTest, PacksMaterialsWithTheirReflectivity )
{
    auto const packed = pack_scene( two_mesh_scene( ) );

    ASSERT_EQ( packed.materials.size( ), 2U );
    EXPECT_EQ( packed.materials[ 1 ].albedo_reflectivity, ( glm::vec4{ 0.9F, 0.8F, 0.7F, 0.5F } ) );
}

} // namespace
} // namespace ltb::ems
