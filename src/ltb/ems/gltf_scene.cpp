// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/gltf_scene.hpp"

// project
#include "ltb/ems/lighting.hpp"
#include "ltb/ems/ltb_ems_config.hpp"
#include "ltb/ems/visible_material.hpp"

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

auto emitter_spectrum( StandardSpectra const& spectra, std::string_view const name )
    -> utils::Result< Spectrum >
{
    if ( name == "fl2" )
    {
        return spectra.illuminant_fl2;
    }
    if ( name == "fl11" )
    {
        return spectra.illuminant_fl11;
    }
    if ( name == "d65" )
    {
        return spectra.illuminant_d65;
    }
    if ( name == "a" )
    {
        return spectra.illuminant_a;
    }
    return LTB_MAKE_UNEXPECTED_ERROR(
        "Unknown emitter spectrum '{}' (use fl2, fl11, d65 or a)",
        name
    );
}

auto convert_material(
    cgltf_material const&              material,
    StandardSpectra const&             spectra,
    std::vector< MaterialData > const& library
) -> utils::Result< Material >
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

    if ( id == "emitter" )
    {
        if ( !extras.contains( "ems_emitter_spectrum" )
             || !extras.contains( "ems_luminance_cd_m2" ) )
        {
            return LTB_MAKE_UNEXPECTED_ERROR(
                "Emitter '{}' needs ems_emitter_spectrum and ems_luminance_cd_m2",
                name
            );
        }
        LTB_CHECK(
            auto const spectrum,
            emitter_spectrum( spectra, extras[ "ems_emitter_spectrum" ].get< std::string >( ) )
        );
        auto const luminance = extras[ "ems_luminance_cd_m2" ].get< float32 >( );
        return Material{
            .name                = name,
            .albedo              = constant_spectrum( 0.0F ),
            .emission_w_m2_sr_nm = radiance_with_luminance( spectrum, spectra.cie_1931, luminance ),
        };
    }

    LTB_CHECK( auto const data, find_material( library, id ) );
    auto const roughness
        = extras.contains( "ems_roughness" ) ? extras[ "ems_roughness" ].get< float32 >( ) : 0.0F;
    LTB_CHECK( auto converted, visible_material( data, roughness ) );
    converted.name = name;
    return converted;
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

auto load_gltf_scene(
    std::filesystem::path const&       file,
    StandardSpectra const&             spectra,
    std::vector< MaterialData > const& library
) -> utils::Result< LoadedScene >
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

    auto  loaded = LoadedScene{ };
    auto& scene  = loaded.scene;

    for ( auto index = 0UZ; index < data->materials_count; ++index )
    {
        LTB_CHECK( auto material, convert_material( data->materials[ index ], spectra, library ) );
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

    scene.lighting = daylight( spectra, sun_direction.value_or( glm::vec3( 0.0F, 0.0F, 1.0F ) ) );
    if ( !sun_direction )
    {
        scene.lighting.sun.reset( );
    }
    LTB_CHECK( validate_scene( scene ) );
    return loaded;
}

auto first_scene_path( ) -> std::filesystem::path
{
    return config::res_dir_path( ) / "scenes" / "first_scene.glb";
}

} // namespace ltb::ems
