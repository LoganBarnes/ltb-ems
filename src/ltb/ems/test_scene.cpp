// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#include "ltb/ems/test_scene.hpp"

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

auto test_scene_transforms( ) -> std::vector< glm::mat4 >
{
    constexpr auto floor_size = glm::vec3( 16.0F, 16.0F, 0.2F );

    // Lowered so its top is at height 0.
    auto const floor
        = glm::translate( glm::identity< glm::mat4 >( ), glm::vec3( 0.0F, 0.0F, -floor_size.z ) )
        * box_on_floor( { 0.0F, 0.0F }, floor_size, 0.0F );

    return {
        floor,
        box_on_floor( { +1.6F, +0.2F }, { 0.9F, 0.9F, 0.9F }, 20.0F ),
        box_on_floor( { -0.4F, +1.7F }, { 0.7F, 0.7F, 1.6F }, 50.0F ),
        box_on_floor( { -1.7F, -0.6F }, { 1.1F, 0.6F, 0.6F }, -15.0F ),
        box_on_floor( { +0.0F, +0.0F }, { 0.8F, 0.8F, 2.2F }, 35.0F ), // The mirror.
        box_on_floor( { +0.6F, -1.8F }, { 0.5F, 0.5F, 0.5F }, 70.0F ),
    };
}

} // namespace ltb::ems
