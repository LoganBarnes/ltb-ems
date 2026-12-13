// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/scene.hpp"

// external
#include <gtest/gtest.h>

// standard
#include <algorithm>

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
            {
                .name      = "mirror",
                .surface   = Surface::Conductor,
                .albedo    = { .wavelengths_nm = { 400.0F, 700.0F }, .values = { 0.2F, 0.8F } },
                .roughness = 0.5F,
            },
        },
        .instances = {
            { .mesh = 1U, .material = 0U },
            { .mesh = 0U, .material = 1U },
            { .mesh = 1U, .material = 1U },
        },
    };
}

/// \brief A visible-light sensor whose channels are easy to recognize once packed.
auto test_sensor( ) -> Sensor
{
    return Sensor{
        .grid = visible_grid,
        .channels
        = { constant_spectrum( 1.0F ), constant_spectrum( 2.0F ), constant_spectrum( 3.0F ) },
        .cie_xyz       = true,
        .display_scale = 683.0F,
    };
}

auto pack( Scene const& scene ) -> PackedScene
{
    return pack_scene( scene, test_sensor( ) );
}

/// \brief The packed values of spectrum `index`.
auto packed_spectrum( PackedScene const& packed, uint32 const index ) -> std::vector< float32 >
{
    auto const first = packed.spectra.begin( ) + ( index * visible_grid.count );
    return { first, first + visible_grid.count };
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
    auto const packed = pack( two_mesh_scene( ) );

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
    auto const packed = pack( two_mesh_scene( ) );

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

TEST( SceneTest, RejectsAnInvalidSpectrum )
{
    auto scene                         = two_mesh_scene( );
    scene.materials[ 1 ].albedo.values = { 0.5F };
    EXPECT_NE( error_of( scene ).find( "albedo of material 'mirror'" ), std::string::npos )
        << error_of( scene );

    scene                                  = two_mesh_scene( );
    scene.lighting.sky_radiance_w_m2_sr_nm = { };
    EXPECT_NE( error_of( scene ).find( "sky radiance" ), std::string::npos ) << error_of( scene );
}

TEST( SceneTest, RejectsRoughnessOutsideZeroToOne )
{
    auto scene                     = two_mesh_scene( );
    scene.materials[ 1 ].roughness = 1.5F;
    EXPECT_NE( error_of( scene ).find( "roughness 1.5" ), std::string::npos ) << error_of( scene );
}

TEST( SceneTest, RejectsADielectricWithoutAPositiveIndex )
{
    auto scene                   = two_mesh_scene( );
    scene.materials[ 1 ].surface = Surface::Dielectric;
    scene.materials[ 1 ].ior_n   = constant_spectrum( 0.0F );
    EXPECT_NE( error_of( scene ).find( "positive refractive index" ), std::string::npos )
        << error_of( scene );
}

TEST( SceneTest, FlagsDielectricsWhoseIndexVariesAsDispersive )
{
    auto scene                   = two_mesh_scene( );
    scene.materials[ 0 ].surface = Surface::Dielectric;
    scene.materials[ 1 ].surface = Surface::Dielectric;
    scene.materials[ 1 ].ior_n
        = { .wavelengths_nm = { 400.0F, 700.0F }, .values = { 1.53F, 1.51F } };

    auto const packed = pack( scene );
    EXPECT_EQ( packed.materials[ 0 ].flags, 0U );
    EXPECT_EQ( packed.materials[ 1 ].flags, dispersive_flag );

    // Only dielectrics refract.
    scene.materials[ 1 ].surface = Surface::Conductor;
    EXPECT_EQ( pack( scene ).materials[ 1 ].flags, 0U );

    // Changes too small to bend wavelengths apart (X-rays) don't count.
    scene.materials[ 1 ].surface = Surface::Dielectric;
    scene.materials[ 1 ].ior_n
        = { .wavelengths_nm = { 400.0F, 700.0F }, .values = { 0.9999990F, 0.9999999F } };
    EXPECT_EQ( pack( scene ).materials[ 1 ].flags, 0U );
}

TEST( SceneTest, RejectsASunWithNoDirection )
{
    auto scene         = two_mesh_scene( );
    scene.lighting.sun = Sun{ .direction_to_sun = { 0.0F, 0.0F, 0.0F } };
    EXPECT_NE( error_of( scene ).find( "direction to the sun" ), std::string::npos )
        << error_of( scene );
}

TEST( SceneTest, PacksTheSensorChannelsFirst )
{
    auto const packed = pack( two_mesh_scene( ) );

    ASSERT_EQ( packed.spectra.size( ) % visible_grid.count, 0U );
    EXPECT_EQ( packed_spectrum( packed, Channel0Spectrum ).front( ), 1.0F );
    EXPECT_EQ( packed_spectrum( packed, Channel1Spectrum ).back( ), 2.0F );
    EXPECT_EQ( packed_spectrum( packed, Channel2Spectrum ).front( ), 3.0F );

    EXPECT_EQ( packed.lighting.grid_first_nm, 380.0F );
    EXPECT_EQ( packed.lighting.grid_step, 1.0F );
    EXPECT_EQ( packed.lighting.grid_flags, cie_xyz_flag );
    EXPECT_EQ( packed.lighting.display_scale, 683.0F );
}

TEST( SceneTest, PacksAWavelengthSamplingTableFromZeroToOne )
{
    auto const cdf = packed_spectrum( pack( two_mesh_scene( ) ), WavelengthCdfTable );
    EXPECT_EQ( cdf.front( ), 0.0F );
    EXPECT_NEAR( cdf.back( ), 1.0F, 1e-6F );
    EXPECT_TRUE( std::ranges::is_sorted( cdf ) );
}

TEST( SceneTest, SamplesWavelengthsWhereTheLightsShine )
{
    // A lamp that only emits at 600-610 nm: the table puts more than the even share there.
    auto scene                               = two_mesh_scene( );
    scene.materials[ 0 ].emission_w_m2_sr_nm = Spectrum{
        .wavelengths_nm = { 599.9F, 600.0F, 610.0F, 610.1F },
        .values         = { 0.0F, 1.0F, 1.0F, 0.0F }
    };
    auto const cdf   = packed_spectrum( pack( scene ), WavelengthCdfTable );
    auto const share = cdf[ 230 ] - cdf[ 220 ]; // 600 to 610 nm.
    EXPECT_GT( share, 0.3F );
    EXPECT_LT( share, 0.5F );
    ASSERT_FALSE( pack( scene ).emitters.empty( ) );
}

TEST( SceneTest, EmittersKnowTheirSamplingDensityPerArea )
{
    // The only emitter: every pick lands on it, so the density is one over its area.
    auto scene                               = two_mesh_scene( );
    scene.materials[ 0 ].emission_w_m2_sr_nm = constant_spectrum( 1.0F );
    auto const packed                        = pack( scene );
    auto       area                          = 0.0F;
    for ( auto const& emitter : packed.emitters )
    {
        auto const p0 = glm::vec3( emitter.p0_cdf );
        area += 0.5F
              * glm::length(
                    glm::cross(
                        glm::vec3( emitter.p1_probability ) - p0,
                        glm::vec3( emitter.p2_material ) - p0
                    )
              );
    }
    ASSERT_GT( area, 0.0F );
    EXPECT_NEAR( packed.materials[ 0 ].emitter_density_per_m2, 1.0F / area, 1e-4F / area );
    EXPECT_EQ( packed.materials[ 1 ].emitter_density_per_m2, 0.0F );
}

TEST( SceneTest, PacksLogarithmicGrids )
{
    auto sensor       = test_sensor( );
    sensor.grid       = log_grid( 1000.0F, 4000.0F, band_sample_count );
    sensor.cie_xyz    = false;
    auto const packed = pack_scene( two_mesh_scene( ), sensor );
    EXPECT_EQ( packed.lighting.grid_flags, logarithmic_grid_flag );
    EXPECT_NEAR( packed.lighting.grid_step, 2.0F / 400.0F, 1e-7F );
    EXPECT_EQ( packed.spectra.size( ) % band_sample_count, 0U );
}

TEST( SceneTest, PacksMaterialTemperatures )
{
    auto scene                         = two_mesh_scene( );
    scene.materials[ 1 ].temperature_k = 310.0F;
    EXPECT_EQ( pack( scene ).materials[ 1 ].temperature_k, 310.0F );
}

TEST( SceneTest, PacksMaterialsWithTheirSpectra )
{
    auto const packed = pack( two_mesh_scene( ) );

    ASSERT_EQ( packed.materials.size( ), 2U );
    EXPECT_EQ( packed.materials[ 1 ].surface, static_cast< uint32 >( Surface::Conductor ) );
    EXPECT_EQ( packed.materials[ 1 ].roughness, 0.5F );
    EXPECT_EQ( packed.materials[ 1 ].flags, 0U );

    // Sampled every nanometer from 380 nm: 400 nm is the 21st value, 700 nm the 321st.
    auto const albedo = packed_spectrum( packed, packed.materials[ 1 ].albedo_spectrum );
    EXPECT_FLOAT_EQ( albedo[ 20 ], 0.2F );
    EXPECT_FLOAT_EQ( albedo[ 170 ], 0.5F );
    EXPECT_FLOAT_EQ( albedo[ 320 ], 0.8F );

    EXPECT_FLOAT_EQ(
        packed_spectrum( packed, packed.materials[ 0 ].albedo_spectrum )[ 100 ],
        0.8F
    );
}

TEST( SceneTest, PacksTheLighting )
{
    auto scene                             = two_mesh_scene( );
    scene.lighting.sky_radiance_w_m2_sr_nm = constant_spectrum( 0.25F );

    auto const no_sun = pack( scene );
    EXPECT_EQ( no_sun.lighting.direction_to_sun.w, 0.0F );
    EXPECT_EQ( no_sun.lighting.sky_spectrum, SkySpectrum );
    EXPECT_EQ( no_sun.lighting.sun_spectrum, SunSpectrum );
    EXPECT_EQ( packed_spectrum( no_sun, SkySpectrum )[ 7 ], 0.25F );
    EXPECT_EQ( packed_spectrum( no_sun, SunSpectrum )[ 7 ], 0.0F );

    scene.lighting.sun = Sun{
        .direction_to_sun   = { 0.0F, 3.0F, 4.0F },
        .irradiance_w_m2_nm = constant_spectrum( 1.5F )
    };
    auto const sun = pack( scene );
    EXPECT_EQ( sun.lighting.direction_to_sun, ( glm::vec4{ 0.0F, 0.6F, 0.8F, 1.0F } ) );
    EXPECT_EQ( packed_spectrum( sun, SunSpectrum )[ 7 ], 1.5F );
}

} // namespace
} // namespace ltb::ems
