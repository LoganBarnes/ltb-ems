// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/scene.hpp"

// standard
#include <algorithm>
#include <ranges>

namespace ltb::ems
{
namespace
{

auto validate_mesh( TriangleMesh const& mesh, size_t const mesh_index ) -> utils::Result< void >
{
    if ( mesh.indices.empty( ) || ( 0U != ( mesh.indices.size( ) % 3U ) ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Mesh {} has {} indices, but needs a positive multiple of 3 (one triple per "
            "triangle)",
            mesh_index,
            mesh.indices.size( )
        );
    }

    auto const vertex_count = mesh.positions.size( );
    if ( auto const highest = std::ranges::max( mesh.indices ); highest >= vertex_count )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Mesh {} refers to vertex {}, but only has {} vertices",
            mesh_index,
            highest,
            vertex_count
        );
    }
    return utils::success( );
}

/// \brief Appends one mesh to the packed arrays.
struct PackMesh
{
    PackedScene& packed;

    auto operator( )( TriangleMesh const& mesh ) const -> void
    {
        packed.meshes.push_back( {
            .base_vertex    = static_cast< uint32 >( packed.positions.size( ) ),
            .vertex_count   = static_cast< uint32 >( mesh.positions.size( ) ),
            .first_index    = static_cast< uint32 >( packed.indices.size( ) ),
            .triangle_count = static_cast< uint32 >( mesh.indices.size( ) / 3U ),
        } );
        packed.positions.append_range( mesh.positions );
        packed.indices.append_range( mesh.indices );
    }
};

/// \brief The hit shader's view of an instance, given where its mesh was packed.
struct ToInstanceRecord
{
    std::vector< MeshRange > const& meshes;

    auto operator( )( Instance const& instance ) const -> InstanceRecord
    {
        auto const& mesh = meshes[ instance.mesh ];
        return {
            .base_vertex = mesh.base_vertex,
            .first_index = mesh.first_index,
            .material    = instance.material,
        };
    }
};

auto to_material_record( Material const& material ) -> MaterialRecord
{
    return { .albedo_reflectivity = glm::vec4( material.albedo, material.reflectivity ) };
}

} // namespace

auto validate_scene( Scene const& scene ) -> utils::Result< void >
{
    if ( scene.instances.empty( ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "The scene has no instances, so there is nothing to render"
        );
    }

    for ( auto const [ mesh_index, mesh ] : std::views::enumerate( scene.meshes ) )
    {
        LTB_CHECK( validate_mesh( mesh, static_cast< size_t >( mesh_index ) ) );
    }

    for ( auto const [ instance_index, instance ] : std::views::enumerate( scene.instances ) )
    {
        if ( instance.mesh >= scene.meshes.size( ) )
        {
            return LTB_MAKE_UNEXPECTED_ERROR(
                "Instance {} uses mesh {}, but the scene only has {} meshes",
                instance_index,
                instance.mesh,
                scene.meshes.size( )
            );
        }
        if ( instance.material >= scene.materials.size( ) )
        {
            return LTB_MAKE_UNEXPECTED_ERROR(
                "Instance {} uses material {}, but the scene only has {} materials",
                instance_index,
                instance.material,
                scene.materials.size( )
            );
        }
    }
    return utils::success( );
}

auto pack_scene( Scene const& scene ) -> PackedScene
{
    auto packed = PackedScene{ };
    std::ranges::for_each( scene.meshes, PackMesh{ packed } );
    packed.instances = scene.instances | std::views::transform( ToInstanceRecord{ packed.meshes } )
                     | std::ranges::to< std::vector >( );
    packed.materials = scene.materials | std::views::transform( to_material_record )
                     | std::ranges::to< std::vector >( );
    return packed;
}

} // namespace ltb::ems
