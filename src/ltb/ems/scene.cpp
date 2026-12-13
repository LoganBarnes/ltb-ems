// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/scene.hpp"

// standard
#include <algorithm>
#include <array>
#include <format>
#include <numeric>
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

auto append_spectrum( PackedScene& packed, Spectrum const& spectrum ) -> uint32
{
    auto const index = static_cast< uint32 >( packed.spectra.size( ) / visible_grid.count );
    packed.spectra.append_range( sample( spectrum, visible_grid ) );
    return index;
}

auto pack_lighting( PackedScene& packed, Lighting const& lighting ) -> void
{
    packed.lighting.sky_spectrum = append_spectrum( packed, lighting.sky_radiance_w_m2_sr_nm );
    packed.lighting.sun_spectrum = append_spectrum(
        packed,
        lighting.sun ? lighting.sun->irradiance_w_m2_nm : constant_spectrum( 0.0F )
    );

    if ( lighting.sun )
    {
        packed.lighting.direction_to_sun
            = glm::vec4( glm::normalize( lighting.sun->direction_to_sun ), 1.0F );
    }
}

/// \brief Whether `spectrum` changes over the visible range.
auto varies( Spectrum const& spectrum ) -> bool
{
    auto const [ lowest, highest ] = std::ranges::minmax( sample( spectrum, visible_grid ) );
    return ( highest - lowest ) > 1e-6F;
}

/// \brief Appends a material's spectra and returns the record that points to them.
struct PackMaterial
{
    PackedScene& packed;

    auto operator( )( Material const& material ) const -> MaterialRecord
    {
        auto const dispersive
            = ( Surface::Dielectric == material.surface ) && varies( material.ior_n );
        return {
            .surface             = static_cast< uint32 >( material.surface ),
            .albedo_spectrum     = append_spectrum( packed, material.albedo ),
            .ior_n_spectrum      = append_spectrum( packed, material.ior_n ),
            .ior_k_spectrum      = append_spectrum( packed, material.ior_k ),
            .absorption_spectrum = append_spectrum( packed, material.absorption_per_m ),
            .emission_spectrum   = append_spectrum( packed, material.emission_w_m2_sr_nm ),
            .roughness           = material.roughness,
            .flags               = dispersive ? dispersive_flag : 0U,
        };
    }
};

auto validate_material( Material const& material ) -> utils::Result< void >
{
    auto const spectra = std::array{
        std::pair{ &material.albedo, "albedo" },
        std::pair{ &material.ior_n, "refractive index (n)" },
        std::pair{ &material.ior_k, "extinction coefficient (k)" },
        std::pair{ &material.absorption_per_m, "absorption" },
        std::pair{ &material.emission_w_m2_sr_nm, "emission" },
    };
    for ( auto const& [ spectrum, what ] : spectra )
    {
        LTB_CHECK( validate_spectrum(
            *spectrum,
            std::format( "{} of material '{}'", what, material.name )
        ) );
    }
    if ( ( material.roughness < 0.0F ) || ( material.roughness > 1.0F ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Material '{}' has roughness {}, but it must be from 0 to 1",
            material.name,
            material.roughness
        );
    }
    if ( ( Surface::Dielectric == material.surface )
         && std::ranges::any_of( material.ior_n.values, []( float32 const n ) {
                return n <= 0.0F;
            } ) )
    {
        return LTB_MAKE_UNEXPECTED_ERROR(
            "Dielectric material '{}' needs a positive refractive index",
            material.name
        );
    }
    return utils::success( );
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

    for ( auto const& material : scene.materials )
    {
        LTB_CHECK( validate_material( material ) );
    }
    LTB_CHECK( validate_spectrum( scene.lighting.sky_radiance_w_m2_sr_nm, "sky radiance" ) );
    if ( auto const& sun = scene.lighting.sun )
    {
        LTB_CHECK( validate_spectrum( sun->irradiance_w_m2_nm, "sun irradiance" ) );
        if ( glm::length( sun->direction_to_sun ) <= 0.0F )
        {
            return LTB_MAKE_UNEXPECTED_ERROR( "The direction to the sun must not be zero" );
        }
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

namespace
{

auto world_position( Instance const& instance, TriangleMesh const& mesh, size_t const index )
    -> glm::vec3
{
    return glm::vec3(
        instance.world_from_object * glm::vec4( mesh.positions[ mesh.indices[ index ] ], 1.0F )
    );
}

/// \brief Every triangle of every instance whose material emits, in world space, with the
///        probabilities of picking each (proportional to area times luminance).
auto pack_emitters( PackedScene& packed, Scene const& scene, Spectrum const& y_bar ) -> void
{
    auto weights = std::vector< float64 >{ };
    for ( auto const& instance : scene.instances )
    {
        auto const& material = scene.materials[ instance.material ];
        auto const  luminance
            = integrate_product( material.emission_w_m2_sr_nm, y_bar, visible_grid );
        if ( luminance <= 0.0F )
        {
            continue;
        }
        auto const& mesh = scene.meshes[ instance.mesh ];
        for ( auto first = 0UZ; first + 2UZ < mesh.indices.size( ); first += 3UZ )
        {
            auto const p0   = world_position( instance, mesh, first );
            auto const p1   = world_position( instance, mesh, first + 1UZ );
            auto const p2   = world_position( instance, mesh, first + 2UZ );
            auto const area = 0.5F * glm::length( glm::cross( p1 - p0, p2 - p0 ) );
            if ( area <= 0.0F )
            {
                continue;
            }
            weights.push_back(
                static_cast< float64 >( area ) * static_cast< float64 >( luminance )
            );
            packed.emitters.push_back( {
                .p0_cdf         = glm::vec4( p0, 0.0F ),
                .p1_probability = glm::vec4( p1, 0.0F ),
                .p2_material    = glm::vec4( p2, static_cast< float32 >( instance.material ) ),
            } );
        }
    }

    auto const total = std::accumulate( weights.begin( ), weights.end( ), 0.0 );
    auto       cdf   = 0.0;
    for ( auto index = 0UZ; index < weights.size( ); ++index )
    {
        cdf += weights[ index ] / total;
        packed.emitters[ index ].p0_cdf.w = static_cast< float32 >( cdf );
        packed.emitters[ index ].p1_probability.w
            = static_cast< float32 >( weights[ index ] / total );
    }
    if ( !packed.emitters.empty( ) )
    {
        packed.emitters.back( ).p0_cdf.w = 1.0F; // Exactly, despite rounding.
    }
    packed.lighting.emitter_count = static_cast< uint32 >( packed.emitters.size( ) );
    if ( packed.emitters.empty( ) )
    {
        packed.emitters.emplace_back( );
    }
}

} // namespace

auto pack_scene(
    Scene const&    scene,
    Spectrum const& x_bar,
    Spectrum const& y_bar,
    Spectrum const& z_bar
) -> PackedScene
{
    auto packed = PackedScene{ };
    std::ranges::for_each( scene.meshes, PackMesh{ packed } );
    packed.instances = scene.instances | std::views::transform( ToInstanceRecord{ packed.meshes } )
                     | std::ranges::to< std::vector >( );

    // In `PackedSpectrum` order.
    append_spectrum( packed, x_bar );
    append_spectrum( packed, y_bar );
    append_spectrum( packed, z_bar );
    pack_lighting( packed, scene.lighting );
    packed.materials = scene.materials | std::views::transform( PackMaterial{ packed } )
                     | std::ranges::to< std::vector >( );
    pack_emitters( packed, scene, y_bar );
    return packed;
}

} // namespace ltb::ems
