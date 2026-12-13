// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/test_scene.hpp"

// project
#include "ltb/ems/lighting.hpp"
#include "ltb/ems/optics.hpp"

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

auto triangular_prism_mesh( ) -> TriangleMesh
{
    return {
        .positions = {
            { -0.5F, -0.5F, -0.5F },
            { +0.5F, -0.5F, -0.5F },
            { +0.0F, -0.5F, +0.5F },
            { -0.5F, +0.5F, -0.5F },
            { +0.5F, +0.5F, -0.5F },
            { +0.0F, +0.5F, +0.5F },
        },
        .indices = {
            0U, 1U, 2U,             // front
            3U, 5U, 4U,             // back
            0U, 4U, 1U, 0U, 3U, 4U, // bottom
            0U, 2U, 5U, 0U, 5U, 3U, // left
            1U, 4U, 5U, 1U, 5U, 2U, // right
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

    // Big enough that its edge is close to the horizon from anywhere near the boxes.
    constexpr auto floor_size = glm::vec3( 200.0F, 200.0F, 0.2F );

    // Lowered so its top is at height 0.
    auto const floor
        = glm::translate( glm::identity< glm::mat4 >( ), glm::vec3( 0.0F, 0.0F, -floor_size.z ) )
        * box_on_floor( { 0.0F, 0.0F }, floor_size, 0.0F );

    enum MeshIndex : uint32
    {
        Box,
        Prism,
    };

    enum MaterialIndex : uint32
    {
        Floor,
        Red,
        Green,
        Blue,
        Aluminum,
        Gold,
        GreenGlass,
        FlintGlass,
    };

    // Illustrative, not measured: absorbs red and blue more than green, like tinted glass.
    auto const green_tint = Spectrum{
        .wavelengths_nm = { 400.0F, 500.0F, 550.0F, 600.0F, 700.0F },
        .values         = { 4.0F, 0.8F, 0.4F, 1.5F, 5.0F },
    };

    return Scene{
        .meshes    = { unit_box_mesh( ), triangular_prism_mesh( ) },
        .materials = {
            { .name = "floor", .albedo = neutral },
            { .name = "red", .albedo = red },
            { .name = "green", .albedo = green },
            { .name = "blue", .albedo = blue },
            {
                .name    = "polished aluminum",
                .surface = Surface::Conductor,
                .ior_n   = spectra.aluminum.n,
                .ior_k   = spectra.aluminum.k,
            },
            {
                .name      = "rough gold",
                .surface   = Surface::Conductor,
                .ior_n     = spectra.gold.n,
                .ior_k     = spectra.gold.k,
                .roughness = 0.25F,
            },
            {
                .name             = "green glass",
                .surface          = Surface::Dielectric,
                .ior_n            = sellmeier_ior( schott_n_bk7 ),
                .absorption_per_m = green_tint,
            },
            {
                .name    = "flint glass",
                .surface = Surface::Dielectric,
                .ior_n   = sellmeier_ior( schott_sf11 ),
            },
        },
        .instances = {
            { .mesh = Box, .material = Floor, .world_from_object = floor },
            { .mesh = Box, .material = Red, .world_from_object = box_on_floor( { +1.6F, +0.2F }, { 0.9F, 0.9F, 0.9F }, 20.0F ) },
            { .mesh = Box, .material = Green, .world_from_object = box_on_floor( { -0.4F, +1.7F }, { 0.7F, 0.7F, 1.6F }, 50.0F ) },
            { .mesh = Box, .material = Blue, .world_from_object = box_on_floor( { -1.7F, -0.6F }, { 1.1F, 0.6F, 0.6F }, -15.0F ) },
            { .mesh = Box, .material = Aluminum, .world_from_object = box_on_floor( { +0.0F, +0.0F }, { 0.8F, 0.8F, 2.2F }, 35.0F ) },
            { .mesh = Box, .material = Gold, .world_from_object = box_on_floor( { +0.6F, -1.8F }, { 0.6F, 0.6F, 0.6F }, 70.0F ) },
            { .mesh = Box, .material = GreenGlass, .world_from_object = box_on_floor( { -0.9F, -2.1F }, { 0.6F, 0.6F, 0.6F }, 10.0F ) },
            { .mesh = Prism, .material = FlintGlass, .world_from_object = box_on_floor( { +2.1F, -1.6F }, { 0.5F, 1.2F, 0.45F }, 30.0F ) },
        },
        .lighting = daylight( spectra, { 0.5F, -0.3F, 1.0F } ),
    };
}

} // namespace ltb::ems
