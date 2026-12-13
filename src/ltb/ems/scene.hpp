// ///////////////////////////////////////////////////////////////////////////////////////
// A Logan Thomas Barnes project
// ///////////////////////////////////////////////////////////////////////////////////////
#pragma once

// project
#include "ltb/utils/result.hpp"
#include "ltb/utils/types.hpp"

// external
#include <glm/glm.hpp>

// standard
#include <string>
#include <vector>

namespace ltb::ems
{

/// \brief An indexed triangle mesh (three indices per triangle, counter-clockwise when
///        seen from outside).
struct TriangleMesh
{
    std::vector< glm::vec3 > positions = { };
    std::vector< uint32 >    indices   = { };
};

/// \brief How a surface reflects light.
///
/// A placeholder RGB model until the spectral materials of Phase 2/3 replace it.
struct Material
{
    std::string name = { };

    /// \brief The fraction of light reflected in each RGB channel (0 to 1).
    glm::vec3 albedo = { 0.8F, 0.8F, 0.8F };

    /// \brief The fraction of reflections that are mirror-like (0 matte, 1 mirror).
    float32 reflectivity = 0.0F;
};

/// \brief A mesh placed in the world with a material.
struct Instance
{
    uint32    mesh              = 0U;
    uint32    material          = 0U;
    glm::mat4 world_from_object = glm::mat4( 1.0F );
};

struct Scene
{
    std::vector< TriangleMesh > meshes    = { };
    std::vector< Material >     materials = { };
    std::vector< Instance >     instances = { };
};

/// \brief Checks that `scene` can be rendered: it has instances, and every index (mesh,
///        material, vertex) refers to something that exists.
auto validate_scene( Scene const& scene ) -> utils::Result< void >;

/// \brief Where one mesh's data starts in the packed arrays.
struct MeshRange
{
    uint32 base_vertex    = 0U;
    uint32 vertex_count   = 0U;
    uint32 first_index    = 0U;
    uint32 triangle_count = 0U;
};

/// \brief What the hit shader needs to know about an instance. Matches `InstanceRecord`
///        in `scene.glsl` byte for byte.
struct InstanceRecord
{
    uint32 base_vertex = 0U;
    uint32 first_index = 0U;
    uint32 material    = 0U;
    uint32 padding     = 0U;
};

static_assert( sizeof( InstanceRecord ) == 16U, "Must match InstanceRecord in scene.glsl" );

/// \brief A material as the hit shader reads it. Matches `MaterialRecord` in `scene.glsl`.
struct MaterialRecord
{
    /// \brief RGB albedo, and reflectivity in w.
    glm::vec4 albedo_reflectivity = { };
};

static_assert( sizeof( MaterialRecord ) == 16U, "Must match MaterialRecord in scene.glsl" );

/// \brief Every mesh's vertices and indices in one array each (indices stay relative to
///        their mesh), plus a record for each instance and material.
struct PackedScene
{
    std::vector< glm::vec3 >      positions = { };
    std::vector< uint32 >         indices   = { };
    std::vector< MeshRange >      meshes    = { };
    std::vector< InstanceRecord > instances = { };
    std::vector< MaterialRecord > materials = { };
};

/// \brief Packs a scene that `validate_scene` accepted.
[[nodiscard( "Const computation" )]]
auto pack_scene( Scene const& scene ) -> PackedScene;

} // namespace ltb::ems
