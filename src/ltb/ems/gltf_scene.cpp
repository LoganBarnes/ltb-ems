// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/gltf_scene.hpp"

// project
#include "ltb/ems/ltb_ems_config.hpp"

// external
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#include <glm/gtc/type_ptr.hpp>
#include <nlohmann/json.hpp>

// standard
#include <map>
#include <memory>

namespace ltb::ems
{
namespace
{

/// \brief Frees parsed glTF data.
struct FreeGltf
{
    auto operator( )( cgltf_data* const data ) const -> void
    {
        cgltf_free( data );
    }
};

using GltfData = std::unique_ptr< cgltf_data, FreeGltf >;

/// \brief glTF is Y up; the renderer is Z up: (x, y, z) -> (x, -z, y).
auto z_up_from_y_up( ) -> glm::mat4
{
    return {
        { 1.0F, 0.0F, 0.0F, 0.0F },
        { 0.0F, 0.0F, 1.0F, 0.0F },
        { 0.0F, -1.0F, 0.0F, 0.0F },
        { 0.0F, 0.0F, 0.0F, 1.0F },
    };
}

auto world_transform( cgltf_node const& node ) -> glm::mat4
{
    auto matrix = glm::mat4( 1.0F );
    cgltf_node_transform_world( &node, glm::value_ptr( matrix ) );
    return z_up_from_y_up( ) * matrix;
}

auto name_of( char const* const name, std::string_view const fallback ) -> std::string
{
    return name != nullptr ? std::string{ name } : std::string{ fallback };
}

/// \brief A number from `extras`, if it has one.
auto number( nlohmann::json const& extras, char const* const key ) -> std::optional< float32 >
{
    if ( extras.contains( key ) && extras[ key ].is_number( ) )
    {
        return extras[ key ].get< float32 >( );
    }
    return std::nullopt;
}

auto convert_emitter( nlohmann::json const& extras, std::string_view const name )
    -> utils::Result< std::optional< EmitterDescription > >
{
    if ( !extras.contains( "ems_emitter_spectrum" ) )
    {
        return std::nullopt;
    }
    auto emitter
        = EmitterDescription{ .spectrum = extras[ "ems_emitter_spectrum" ].get< std::string >( ) };
    auto const lamp = ( emitter.spectrum == "fl2" ) || ( emitter.spectrum == "fl11" )
                   || ( emitter.spectrum == "d65" ) || ( emitter.spectrum == "a" );
    auto const line = ( emitter.spectrum == "magnetron" ) || ( emitter.spectrum == "fm" );
    auto const tube = emitter.spectrum == "xray_tube";
    if ( !lamp && !line && !tube )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Emitter '{}' has unknown spectrum '{}' (use fl2, fl11, d65, a, xray_tube, magnetron "
            "or fm)",
            name,
            emitter.spectrum
        );
    }

    auto const luminance = number( extras, "ems_luminance_cd_m2" );
    auto const power     = number( extras, "ems_power_w" );
    auto const frequency = number( extras, "ems_frequency_mhz" );
    auto const bandwidth = number( extras, "ems_bandwidth_mhz" );
    if ( lamp && !luminance )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "Emitter '{}' needs ems_luminance_cd_m2", name );
    }
    if ( ( line || tube ) && !power )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "Emitter '{}' needs ems_power_w", name );
    }
    if ( line && !( frequency && bandwidth ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Emitter '{}' needs ems_frequency_mhz and ems_bandwidth_mhz",
            name
        );
    }
    emitter.luminance_cd_m2 = luminance.value_or( 0.0F );
    emitter.power_w         = power.value_or( 0.0F );
    emitter.tube_kv         = number( extras, "ems_tube_kv" ).value_or( emitter.tube_kv );
    emitter.frequency_mhz   = frequency.value_or( 0.0F );
    emitter.bandwidth_mhz   = bandwidth.value_or( 0.0F );
    return emitter;
}

auto convert_material( cgltf_material const& material ) -> utils::Result< MaterialDescription >
{
    auto const name = name_of( material.name, "unnamed" );
    if ( material.extras.data == nullptr )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Material '{}' has no extras naming its ems_material",
            name
        );
    }
    auto const extras = nlohmann::json::parse( material.extras.data, nullptr, false );
    if ( extras.is_discarded( ) || !extras.contains( "ems_material" )
         || !extras[ "ems_material" ].is_string( ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Material '{}' needs a string ems_material in its extras",
            name
        );
    }
    auto const id = extras[ "ems_material" ].get< std::string >( );

    auto description = MaterialDescription{
        .name          = name,
        .library_id    = id == "emitter" ? std::string{ } : id,
        .roughness     = number( extras, "ems_roughness" ).value_or( 0.0F ),
        .temperature_k = number( extras, "ems_temperature_k" ).value_or( room_temperature_k ),
    };
    LTB_CHECK( description.emitter, convert_emitter( extras, name ) );
    if ( ( id == "emitter" ) && !description.emitter )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "Emitter '{}' needs ems_emitter_spectrum", name );
    }

    auto const opening = number( extras, "ems_mesh_opening_m" );
    auto const open    = number( extras, "ems_mesh_open_fraction" );
    auto const thick   = number( extras, "ems_mesh_thickness_m" );
    if ( opening || open || thick )
    {
        if ( !( opening && open && thick ) || ( *open <= 0.0F ) || ( *open > 1.0F )
             || ( *thick <= 0.0F ) )
        {
            return LTB_MAKE_UNEXPECTED_ERROR(
                "Mesh material '{}' needs ems_mesh_opening_m, ems_mesh_open_fraction (0 to 1) and "
                "a positive ems_mesh_thickness_m",
                name
            );
        }
        description.mesh
            = MetalMesh{ .opening_m = *opening, .open_fraction = *open, .thickness_m = *thick };
    }
    return description;
}

/// \brief The triangles of a primitive, in object space.
auto convert_primitive( cgltf_primitive const& primitive, std::string_view const where )
    -> utils::Result< TriangleMesh >
{
    if ( primitive.type != cgltf_primitive_type_triangles )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "{}: only triangle primitives are supported", where );
    }
    auto const* positions = static_cast< cgltf_accessor const* >( nullptr );
    for ( auto index = 0UZ; index < primitive.attributes_count; ++index )
    {
        if ( primitive.attributes[ index ].type == cgltf_attribute_type_position )
        {
            positions = primitive.attributes[ index ].data;
        }
    }
    if ( positions == nullptr )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "{}: no positions", where );
    }

    auto mesh = TriangleMesh{ };
    mesh.positions.resize( positions->count );
    for ( auto index = 0UZ; index < positions->count; ++index )
    {
        cgltf_accessor_read_float(
            positions,
            index,
            glm::value_ptr( mesh.positions[ index ] ),
            3UZ
        );
    }
    if ( primitive.indices != nullptr )
    {
        mesh.indices.resize( primitive.indices->count );
        for ( auto index = 0UZ; index < primitive.indices->count; ++index )
        {
            mesh.indices[ index ]
                = static_cast< uint32 >( cgltf_accessor_read_index( primitive.indices, index ) );
        }
    }
    else
    {
        mesh.indices.resize( positions->count );
        for ( auto index = 0UZ; index < positions->count; ++index )
        {
            mesh.indices[ index ] = static_cast< uint32 >( index );
        }
    }
    return mesh;
}

auto convert_camera( cgltf_node const& node ) -> NamedView
{
    // A glTF camera looks down its -Z axis with +Y up.
    auto const transform = world_transform( node );
    auto const eye       = glm::vec3( transform[ 3 ] );
    auto const forward   = -glm::normalize( glm::vec3( transform[ 2 ] ) );
    auto const up        = glm::normalize( glm::vec3( transform[ 1 ] ) );
    auto       exposure  = std::optional< float32 >{ };
    if ( node.camera->extras.data != nullptr )
    {
        auto const extras = nlohmann::json::parse( node.camera->extras.data, nullptr, false );
        if ( !extras.is_discarded( ) && extras.contains( "ems_exposure_ev100" )
             && extras[ "ems_exposure_ev100" ].is_number( ) )
        {
            exposure = extras[ "ems_exposure_ev100" ].get< float32 >( );
        }
    }
    return {
        .name = name_of( node.name, "camera" ),
        .view = {
            .eye      = eye,
            .look_at  = eye + forward,
            .vertical = up,
            .fov_y    = node.camera->data.perspective.yfov,
        },
        .exposure_ev100 = exposure,
    };
}

} // namespace

auto load_gltf_scene( std::filesystem::path const& file ) -> utils::Result< SceneDescription >
{
    auto const path    = file.string( );
    auto       options = cgltf_options{ };
    auto*      raw     = static_cast< cgltf_data* >( nullptr );
    if ( cgltf_parse_file( &options, path.c_str( ), &raw ) != cgltf_result_success )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "Could not parse glTF file {}", path );
    }
    auto const data = GltfData{ raw };
    if ( ( cgltf_load_buffers( &options, data.get( ), path.c_str( ) ) != cgltf_result_success )
         || ( cgltf_validate( data.get( ) ) != cgltf_result_success ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Could not load the buffers of glTF file {}, or it is invalid",
            path
        );
    }

    auto  loaded = SceneDescription{ };
    auto& scene  = loaded;

    for ( auto index = 0UZ; index < data->materials_count; ++index )
    {
        LTB_CHECK( auto material, convert_material( data->materials[ index ] ) );
        scene.materials.push_back( std::move( material ) );
    }

    // One renderer mesh per glTF primitive, shared by every node that uses it.
    auto mesh_of_primitive = std::map< cgltf_primitive const*, uint32 >{ };
    auto sun_direction     = std::optional< glm::vec3 >{ };

    for ( auto index = 0UZ; index < data->nodes_count; ++index )
    {
        auto const& node  = data->nodes[ index ];
        auto const  where = std::format( "{}: node '{}'", path, name_of( node.name, "unnamed" ) );

        if ( ( node.camera != nullptr ) && ( node.camera->type == cgltf_camera_type_perspective ) )
        {
            loaded.views.push_back( convert_camera( node ) );
        }
        if ( ( node.light != nullptr ) && ( node.light->type == cgltf_light_type_directional ) )
        {
            // The light shines down its -Z axis, so the sun is along +Z.
            sun_direction = glm::normalize( glm::vec3( world_transform( node )[ 2 ] ) );
        }
        if ( node.mesh == nullptr )
        {
            continue;
        }
        auto const transform = world_transform( node );
        for ( auto p = 0UZ; p < node.mesh->primitives_count; ++p )
        {
            auto const& primitive = node.mesh->primitives[ p ];
            if ( primitive.material == nullptr )
            {
                return LTB_MAKE_UNEXPECTED_ERROR( "{} has a primitive with no material", where );
            }
            if ( !mesh_of_primitive.contains( &primitive ) )
            {
                LTB_CHECK( auto mesh, convert_primitive( primitive, where ) );
                mesh_of_primitive
                    .emplace( &primitive, static_cast< uint32 >( scene.meshes.size( ) ) );
                scene.meshes.push_back( std::move( mesh ) );
            }
            scene.instances.push_back( {
                .mesh = mesh_of_primitive.at( &primitive ),
                .material
                = static_cast< uint32 >( cgltf_material_index( data.get( ), primitive.material ) ),
                .world_from_object = transform,
            } );
        }
    }

    if ( scene.instances.empty( ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR( "{} has no meshes", path );
    }
    loaded.direction_to_sun = sun_direction;
    return loaded;
}

auto first_scene_path( ) -> std::filesystem::path
{
    return config::res_dir_path( ) / "scenes" / "first_scene.glb";
}

} // namespace ltb::ems
