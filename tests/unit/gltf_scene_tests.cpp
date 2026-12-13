// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/gltf_scene.hpp"

// project
#include "ltb/ems/lighting.hpp"

// external
#include <gtest/gtest.h>

// standard
#include <fstream>
#include <ranges>

namespace ltb::ems
{
namespace
{

/// \brief One triangle, (0,0,0), (1,0,0), (0,1,0), little-endian float32, in base64.
constexpr auto triangle_base64
    = std::string_view{ "AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA" };

/// \brief A glTF file with the triangle 1 m up (+Y), a camera 5 m along +Z looking back at
///        the origin, and a light pointing straight down. `material_extras` is the
///        triangle's material's extras.
auto small_gltf( std::string_view const material_extras ) -> std::string
{
    return std::format(
        R"({{
  "asset": {{ "version": "2.0" }},
  "extensionsUsed": [ "KHR_lights_punctual" ],
  "extensions": {{ "KHR_lights_punctual": {{ "lights": [ {{ "type": "directional" }} ] }} }},
  "scene": 0,
  "scenes": [ {{ "nodes": [ 0, 1, 2 ] }} ],
  "nodes": [
    {{ "name": "Triangle", "mesh": 0, "translation": [ 0, 1, 0 ] }},
    {{ "name": "Camera", "camera": 0, "translation": [ 0, 0, 5 ] }},
    {{ "name": "Sun", "rotation": [ -0.70710678, 0, 0, 0.70710678 ],
       "extensions": {{ "KHR_lights_punctual": {{ "light": 0 }} }} }}
  ],
  "cameras": [ {{ "type": "perspective", "perspective": {{ "yfov": 0.5, "znear": 0.1 }},
                "extras": {{ "ems_exposure_ev100": 9.5 }} }} ],
  "materials": [ {{ "name": "Wall", "extras": {} }} ],
  "meshes": [ {{ "primitives": [ {{ "attributes": {{ "POSITION": 0 }}, "material": 0 }} ] }} ],
  "accessors": [ {{ "bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3",
                   "min": [ 0, 0, 0 ], "max": [ 1, 1, 0 ] }} ],
  "bufferViews": [ {{ "buffer": 0, "byteLength": 36 }} ],
  "buffers": [ {{ "byteLength": 36, "uri": "data:application/octet-stream;base64,{}" }} ]
}})",
        material_extras,
        triangle_base64
    );
}

/// \brief Where an instance puts a point of its mesh.
struct WorldPosition
{
    Instance const& instance;

    auto operator( )( glm::vec3 const position ) const -> glm::vec3
    {
        return glm::vec3( instance.world_from_object * glm::vec4( position, 1.0F ) );
    }
};

/// \brief The surface of the material called `name` (a test failure if there is none).
struct SurfaceOf
{
    std::vector< Material > const& materials;

    auto operator( )( std::string_view const name ) const -> Surface
    {
        auto const found = std::ranges::find( materials, name, &Material::name );
        EXPECT_NE( found, materials.end( ) ) << name;
        return found != materials.end( ) ? found->surface : Surface::Diffuse;
    }
};

class GltfSceneTest : public ::testing::Test
{
protected:
    static auto SetUpTestSuite( ) -> void
    {
        auto spectra = load_standard_spectra( );
        ASSERT_TRUE( spectra ) << spectra.error( ).debug_error_message( );
        spectra_     = std::move( *spectra );
        auto library = load_material_library( );
        ASSERT_TRUE( library ) << library.error( ).debug_error_message( );
        library_ = std::move( *library );
    }

    /// \brief Loads `small_gltf( material_extras )` from a file.
    auto load_small( std::string_view const material_extras ) const -> utils::Result< LoadedScene >
    {
        auto const file = std::filesystem::path{ ::testing::TempDir( ) } / "ems_small_scene.gltf";
        std::ofstream{ file } << small_gltf( material_extras );
        return load_gltf_scene( file, spectra_, library_ );
    }

    static StandardSpectra             spectra_;
    static std::vector< MaterialData > library_;
};

StandardSpectra             GltfSceneTest::spectra_ = { };
std::vector< MaterialData > GltfSceneTest::library_ = { };

auto expect_near( glm::vec3 const actual, glm::vec3 const expected ) -> void
{
    EXPECT_NEAR( actual.x, expected.x, 1e-5F );
    EXPECT_NEAR( actual.y, expected.y, 1e-5F );
    EXPECT_NEAR( actual.z, expected.z, 1e-5F );
}

TEST_F( GltfSceneTest, YUpBecomesZUp )
{
    auto const loaded = load_small( R"({ "ems_material": "drywall" })" );
    ASSERT_TRUE( loaded ) << loaded.error( ).debug_error_message( );
    auto const& scene = loaded->scene;

    ASSERT_EQ( scene.meshes.size( ), 1U );
    ASSERT_EQ( scene.instances.size( ), 1U );
    auto const& instance = scene.instances.front( );
    auto const  world    = WorldPosition{ instance };

    // glTF (x, y, z) is (x, -z, y) here: 1 m up is +Z.
    expect_near( world( scene.meshes.front( ).positions[ 0 ] ), { 0.0F, 0.0F, 1.0F } );
    expect_near( world( scene.meshes.front( ).positions[ 2 ] ), { 0.0F, 0.0F, 2.0F } );

    // Winding is kept: the triangle faced +Z (towards the camera), which is now -Y.
    auto const& positions = scene.meshes.front( ).positions;
    auto const  normal    = glm::cross(
        world( positions[ 1 ] ) - world( positions[ 0 ] ),
        world( positions[ 2 ] ) - world( positions[ 0 ] )
    );
    expect_near( glm::normalize( normal ), { 0.0F, -1.0F, 0.0F } );
}

TEST_F( GltfSceneTest, CamerasAndTheSun )
{
    auto const loaded = load_small( R"({ "ems_material": "drywall" })" );
    ASSERT_TRUE( loaded ) << loaded.error( ).debug_error_message( );

    ASSERT_EQ( loaded->views.size( ), 1U );
    auto const& camera = loaded->views.front( );
    EXPECT_EQ( camera.name, "Camera" );
    expect_near( camera.view.eye, { 0.0F, -5.0F, 0.0F } );
    expect_near( glm::normalize( camera.view.look_at - camera.view.eye ), { 0.0F, 1.0F, 0.0F } );
    expect_near( camera.view.vertical, { 0.0F, 0.0F, 1.0F } );
    EXPECT_FLOAT_EQ( camera.view.fov_y, 0.5F );
    EXPECT_EQ( camera.exposure_ev100, 9.5F );

    // The light points straight down, so the sun is overhead.
    ASSERT_TRUE( loaded->scene.lighting.sun );
    expect_near(
        glm::normalize( loaded->scene.lighting.sun->direction_to_sun ),
        { 0.0F, 0.0F, 1.0F }
    );
}

TEST_F( GltfSceneTest, MaterialsComeFromTheLibrary )
{
    auto const loaded = load_small( R"({ "ems_material": "aluminum", "ems_roughness": 0.3 })" );
    ASSERT_TRUE( loaded ) << loaded.error( ).debug_error_message( );
    auto const& material = loaded->scene.materials.front( );
    EXPECT_EQ( material.name, "Wall" );
    EXPECT_EQ( material.surface, Surface::Conductor );
    EXPECT_FLOAT_EQ( material.roughness, 0.3F );
}

TEST_F( GltfSceneTest, EmittersHaveTheirLuminance )
{
    auto const loaded = load_small(
        R"({ "ems_material": "emitter", "ems_emitter_spectrum": "fl11", "ems_luminance_cd_m2": 6000 })"
    );
    ASSERT_TRUE( loaded ) << loaded.error( ).debug_error_message( );
    auto const& material = loaded->scene.materials.front( );
    EXPECT_NEAR(
        luminance_cd_m2( material.emission_w_m2_sr_nm, spectra_.cie_1931 ),
        6000.0F,
        6.0F
    );
    EXPECT_FLOAT_EQ( evaluate( material.albedo, 550.0F ), 0.0F );
}

TEST_F( GltfSceneTest, BadMaterialsAreErrors )
{
    EXPECT_FALSE( load_small( "{ }" ) );
    EXPECT_FALSE( load_small( R"({ "ems_material": "unobtainium" })" ) );
    EXPECT_FALSE( load_small( R"({ "ems_material": "emitter", "ems_emitter_spectrum": "fl2" })" ) );
    EXPECT_FALSE( load_small(
        R"({ "ems_material": "emitter", "ems_emitter_spectrum": "neon", "ems_luminance_cd_m2": 1 })"
    ) );
}

TEST_F( GltfSceneTest, FirstSceneLoads )
{
    auto const loaded = load_gltf_scene( first_scene_path( ), spectra_, library_ );
    ASSERT_TRUE( loaded ) << loaded.error( ).debug_error_message( );

    auto const names = loaded->views | std::views::transform( &NamedView::name )
                     | std::ranges::to< std::vector >( );
    EXPECT_EQ(
        names,
        ( std::vector< std::string >{ "Break room", "Hospital room", "Window view", "Counter" } )
    );
    EXPECT_TRUE( loaded->scene.lighting.sun );
    EXPECT_GT( loaded->scene.instances.size( ), 100U );

    auto const surface_of = SurfaceOf{ loaded->scene.materials };
    EXPECT_EQ( surface_of( "window glass" ), Surface::Dielectric );
    EXPECT_EQ( surface_of( "brushed aluminum" ), Surface::Conductor );
    EXPECT_EQ( surface_of( "drywall" ), Surface::Diffuse );
}

} // namespace
} // namespace ltb::ems
