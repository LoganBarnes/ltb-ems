// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/test_scene.hpp"

// project
#include "ltb/ems/lighting.hpp"

// external
#include <glm/gtc/matrix_transform.hpp>

namespace ltb::ems
{

auto unit_box_mesh( ) -> TriangleMesh
{
    return {
        .positions = {
            { -0.5F, -0.5F, -0.5F },
            { +0.5F, -0.5F, -0.5F },
            { +0.5F, +0.5F, -0.5F },
            { -0.5F, +0.5F, -0.5F },
            { -0.5F, -0.5F, +0.5F },
            { +0.5F, -0.5F, +0.5F },
            { +0.5F, +0.5F, +0.5F },
            { -0.5F, +0.5F, +0.5F },
        },
        .indices = {
            0U, 2U, 1U, 0U, 3U, 2U, // bottom
            4U, 5U, 6U, 4U, 6U, 7U, // top
            0U, 1U, 5U, 0U, 5U, 4U, // front
            2U, 3U, 7U, 2U, 7U, 6U, // back
            1U, 2U, 6U, 1U, 6U, 5U, // right
            3U, 0U, 4U, 3U, 4U, 7U, // left
        },
    };
}

auto box_on_floor( glm::vec2 const position, glm::vec3 const size, float32 const turn_degrees )
    -> glm::mat4
{
    constexpr auto vertical = glm::vec3( 0.0F, 0.0F, 1.0F );

    auto transform = glm::identity< glm::mat4 >( );
    transform      = glm::translate( transform, glm::vec3( position, size.z * 0.5F ) );
    transform      = glm::rotate( transform, glm::radians( turn_degrees ), vertical );
    return glm::scale( transform, size );
}

auto test_scene( StandardSpectra const& spectra ) -> utils::Result< Scene >
{
    auto const& chart = spectra.colorchecker;
    LTB_CHECK( auto const neutral, find_spectrum( chart, "neutral_6.5_(.44_d)" ) );
    LTB_CHECK( auto const red, find_spectrum( chart, "red" ) );
    LTB_CHECK( auto const green, find_spectrum( chart, "green" ) );
    LTB_CHECK( auto const blue, find_spectrum( chart, "blue" ) );
    LTB_CHECK( auto const white, find_spectrum( chart, "white_9.5_(.05_d)" ) );

    // Big enough that its edge is close to the horizon from anywhere near the boxes.
    constexpr auto floor_size = glm::vec3( 200.0F, 200.0F, 0.2F );

    // Lowered so its top is at height 0.
    auto const floor
        = glm::translate( glm::identity< glm::mat4 >( ), glm::vec3( 0.0F, 0.0F, -floor_size.z ) )
        * box_on_floor( { 0.0F, 0.0F }, floor_size, 0.0F );

    enum MaterialIndex : uint32
    {
        Floor,
        Red,
        Green,
        Blue,
        Mirror,
    };

    return Scene{
        .meshes    = { unit_box_mesh( ) },
        .materials = {
            { .name = "floor", .albedo = neutral },
            { .name = "red", .albedo = red },
            { .name = "green", .albedo = green },
            { .name = "blue", .albedo = blue },
            { .name = "mirror", .albedo = white, .reflectivity = 0.9F },
        },
        .instances = {
            { .material = Floor, .world_from_object = floor },
            { .material = Red, .world_from_object = box_on_floor( { +1.6F, +0.2F }, { 0.9F, 0.9F, 0.9F }, 20.0F ) },
            { .material = Green, .world_from_object = box_on_floor( { -0.4F, +1.7F }, { 0.7F, 0.7F, 1.6F }, 50.0F ) },
            { .material = Blue, .world_from_object = box_on_floor( { -1.7F, -0.6F }, { 1.1F, 0.6F, 0.6F }, -15.0F ) },
            { .material = Mirror, .world_from_object = box_on_floor( { +0.0F, +0.0F }, { 0.8F, 0.8F, 2.2F }, 35.0F ) },
            { .material = Red, .world_from_object = box_on_floor( { +0.6F, -1.8F }, { 0.5F, 0.5F, 0.5F }, 70.0F ) },
        },
        .lighting = daylight( spectra, { 0.5F, -0.3F, 1.0F } ),
    };
}

} // namespace ltb::ems
