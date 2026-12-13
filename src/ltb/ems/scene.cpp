// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/scene.hpp"

// project
#include "ltb/ems/optics.hpp"

// standard
#include <algorithm>
#include <array>
#include <cmath>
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

/// \brief Appends a table of `band_sample_count` values.
auto append_table( PackedScene& packed, std::vector< float32 > const& values ) -> uint32
{
    auto const index = static_cast< uint32 >( packed.spectra.size( ) / band_sample_count );
    packed.spectra.append_range( values );
    return index;
}

auto append_spectrum( PackedScene& packed, Spectrum const& spectrum, SpectralGrid const& grid )
    -> uint32
{
    return append_table( packed, sample( spectrum, grid ) );
}

auto pack_lighting( PackedScene& packed, Lighting const& lighting, SpectralGrid const& grid )
    -> void
{
    packed.lighting.sky_spectrum
        = append_spectrum( packed, lighting.sky_radiance_w_m2_sr_nm, grid );
    packed.lighting.sun_spectrum = append_spectrum(
        packed,
        lighting.sun ? lighting.sun->irradiance_w_m2_nm : constant_spectrum( 0.0F ),
        grid
    );

    if ( lighting.sun )
    {
        packed.lighting.direction_to_sun
            = glm::vec4( glm::normalize( lighting.sun->direction_to_sun ), 1.0F );
    }
}

/// \brief Below this change in refractive index across the band, a dielectric isn't
///        dispersive.
constexpr auto dispersive_index_change = 1e-4F;

/// \brief Whether `spectrum` changes by more than `change` over `grid`.
auto varies_by( Spectrum const& spectrum, SpectralGrid const& grid, float32 const change ) -> bool
{
    auto const [ lowest, highest ] = std::ranges::minmax( sample( spectrum, grid ) );
    return ( highest - lowest ) > change;
}

/// \brief Appends a material's spectra and returns the record that points to them.
struct PackMaterial
{
    PackedScene&        packed;
    SpectralGrid const& grid;

    auto operator( )( Material const& material ) const -> MaterialRecord
    {
        // Dispersion only shows where wavelengths bend apart by more than ~1e-4 rad, which
        // takes an index that changes by more than ~1e-4 across the band (X-rays' 1 - 1e-7
        // never does).
        auto const dispersive = ( Surface::Dielectric == material.surface )
                             && varies_by( material.ior_n, grid, dispersive_index_change );
        return {
            .surface             = static_cast< uint32 >( material.surface ),
            .albedo_spectrum     = append_spectrum( packed, material.albedo, grid ),
            .ior_n_spectrum      = append_spectrum( packed, material.ior_n, grid ),
            .ior_k_spectrum      = append_spectrum( packed, material.ior_k, grid ),
            .absorption_spectrum = append_spectrum( packed, material.absorption_per_m, grid ),
            .emission_spectrum   = append_spectrum( packed, material.emission_w_m2_sr_nm, grid ),
            .roughness           = material.roughness,
            .flags               = dispersive ? dispersive_flag : 0U,
            .temperature_k       = material.temperature_k,
        };
    }
};

/// \brief How strongly the sensor responds to `spectrum`: the sum over its channels of the
///        integral of their product.
auto sensor_signal( Spectrum const& spectrum, Sensor const& sensor ) -> float64
{
    auto total = 0.0;
    for ( auto const& channel : sensor.channels )
    {
        total += static_cast< float64 >( integrate_product( spectrum, channel, sensor.grid ) );
    }
    return total;
}

/// \brief Each grid interval's share of `values` (sampled on `grid`), by the trapezoid
///        rule; all zero if `values` integrate to zero.
auto interval_shares( std::vector< float32 > const& values, SpectralGrid const& grid )
    -> std::vector< float64 >
{
    auto shares = std::vector< float64 >( grid.count - 1U );
    auto total  = 0.0;
    for ( auto index = 0U; index + 1U < grid.count; ++index )
    {
        auto const width = static_cast< float64 >(
            grid.wavelength_nm( index + 1U ) - grid.wavelength_nm( index )
        );
        shares[ index ] = 0.5
                        * ( std::abs( static_cast< float64 >( values[ index ] ) )
                            + std::abs( static_cast< float64 >( values[ index + 1U ] ) ) )
                        * width;
        total += shares[ index ];
    }
    for ( auto& share : shares )
    {
        share = total > 0.0 ? share / total : 0.0;
    }
    return shares;
}

/// \brief Adds a light's interval shares (if it has any light in the band) and counts it.
struct AddLightShares
{
    SpectralGrid const&     grid;
    std::vector< float64 >& totals;
    int32&                  count;

    auto operator( )( Spectrum const& spectrum ) const -> void
    {
        auto const shares = interval_shares( sample( spectrum, grid ), grid );
        if ( std::ranges::any_of( shares, []( float64 const share ) { return share > 0.0; } ) )
        {
            std::ranges::transform( totals, shares, totals.begin( ), std::plus{ } );
            ++count;
        }
    }
};

/// \brief The cumulative probability of picking each grid interval for a hero wavelength
///        (see `pack_scene`): `band_sample_count` values from 0 to 1.
auto wavelength_cdf( Scene const& scene, Sensor const& sensor ) -> std::vector< float32 >
{
    auto const& grid      = sensor.grid;
    auto const  intervals = grid.count - 1U;

    // The sensor's total response, and each light's spectrum with equal weight.
    auto response = std::vector< float32 >( grid.count, 0.0F );
    for ( auto const& channel : sensor.channels )
    {
        std::ranges::
            transform( response, sample( channel, grid ), response.begin( ), std::plus{ } );
    }
    auto const sensor_shares = interval_shares( response, grid );

    auto light_shares = std::vector< float64 >( intervals, 0.0 );
    auto light_count  = 0;
    auto add_light    = AddLightShares{ grid, light_shares, light_count };
    for ( auto const& material : scene.materials )
    {
        add_light( material.emission_w_m2_sr_nm );
    }
    if ( scene.lighting.sun )
    {
        add_light( scene.lighting.sun->irradiance_w_m2_nm );
    }
    add_light( scene.lighting.sky_radiance_w_m2_sr_nm );

    // An even spread keeps every wavelength possible (thermal emission is everywhere).
    auto const even_weight   = light_count > 0 ? 0.2 : 0.4;
    auto const sensor_weight = light_count > 0 ? 0.4 : 0.6;
    auto const light_weight  = light_count > 0 ? 0.4 / static_cast< float64 >( light_count ) : 0.0;

    auto cdf = std::vector< float32 >( grid.count, 0.0F );
    auto sum = 0.0;
    for ( auto index = 0U; index < intervals; ++index )
    {
        sum += ( even_weight / intervals ) + ( sensor_weight * sensor_shares[ index ] )
             + ( light_weight * light_shares[ index ] );
        cdf[ index + 1U ] = static_cast< float32 >( sum );
    }
    for ( auto& value : cdf )
    {
        value = static_cast< float32 >( static_cast< float64 >( value ) / sum );
    }
    cdf.back( ) = 1.0F;
    return cdf;
}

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
///        probabilities of picking each (proportional to area times how strongly the sensor
///        responds to its emission).
auto pack_emitters( PackedScene& packed, Scene const& scene, Sensor const& sensor ) -> void
{
    auto signals = std::vector< float64 >{ };
    for ( auto const& material : scene.materials )
    {
        signals.push_back( sensor_signal( material.emission_w_m2_sr_nm, sensor ) );
    }

    auto weights = std::vector< float64 >{ };
    for ( auto const& instance : scene.instances )
    {
        auto const signal = signals[ instance.material ];
        if ( signal <= 0.0 )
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
            weights.push_back( static_cast< float64 >( area ) * signal );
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
    for ( auto index = 0UZ; ( total > 0.0 ) && ( index < packed.materials.size( ) ); ++index )
    {
        packed.materials[ index ].emitter_density_per_m2
            = static_cast< float32 >( signals[ index ] / total );
    }
    packed.lighting.emitter_count = static_cast< uint32 >( packed.emitters.size( ) );
    if ( packed.emitters.empty( ) )
    {
        packed.emitters.emplace_back( );
    }
}

} // namespace

auto pack_scene( Scene const& scene, Sensor const& sensor ) -> PackedScene
{
    auto const& grid   = sensor.grid;
    auto        packed = PackedScene{ };
    std::ranges::for_each( scene.meshes, PackMesh{ packed } );
    packed.instances = scene.instances | std::views::transform( ToInstanceRecord{ packed.meshes } )
                     | std::ranges::to< std::vector >( );

    // In `PackedSpectrum` order.
    for ( auto const& channel : sensor.channels )
    {
        append_spectrum( packed, channel, grid );
    }
    pack_lighting( packed, scene.lighting, grid );
    append_table( packed, wavelength_cdf( scene, sensor ) );
    append_table( packed, airy_radius_table( ) );
    packed.materials = scene.materials | std::views::transform( PackMaterial{ packed, grid } )
                     | std::ranges::to< std::vector >( );
    pack_emitters( packed, scene, sensor );

    packed.lighting.grid_first_nm = grid.first_nm;
    packed.lighting.grid_step     = grid.logarithmic( ) ? grid.log2_step : grid.step_nm;
    packed.lighting.grid_flags    = ( grid.logarithmic( ) ? logarithmic_grid_flag : 0U )
                               | ( sensor.cie_xyz ? cie_xyz_flag : 0U );
    packed.lighting.display_scale = sensor.display_scale;
    return packed;
}

auto surface_area_m2( Scene const& scene, uint32 const material ) -> float32
{
    auto total = 0.0;
    for ( auto const& instance : scene.instances )
    {
        if ( instance.material != material )
        {
            continue;
        }
        auto const& mesh = scene.meshes[ instance.mesh ];
        for ( auto first = 0UZ; first + 2UZ < mesh.indices.size( ); first += 3UZ )
        {
            auto const p0 = world_position( instance, mesh, first );
            auto const p1 = world_position( instance, mesh, first + 1UZ );
            auto const p2 = world_position( instance, mesh, first + 2UZ );
            total += 0.5 * static_cast< float64 >( glm::length( glm::cross( p1 - p0, p2 - p0 ) ) );
        }
    }
    return static_cast< float32 >( total );
}

} // namespace ltb::ems
