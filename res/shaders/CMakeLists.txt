# ##############################################################################
# A Logan Thomas Barnes project
# ##############################################################################
file(
  GLOB_RECURSE LtbEms_SHADERS
  LIST_DIRECTORIES false
  CONFIGURE_DEPENDS
  ${CMAKE_CURRENT_LIST_DIR}/*.vert
  ${CMAKE_CURRENT_LIST_DIR}/*.frag
  ${CMAKE_CURRENT_LIST_DIR}/*.comp
  ${CMAKE_CURRENT_LIST_DIR}/*.rgen
  ${CMAKE_CURRENT_LIST_DIR}/*.rmiss
  ${CMAKE_CURRENT_LIST_DIR}/*.rchit
  ${CMAKE_CURRENT_LIST_DIR}/*.rahit
)
file(
  GLOB_RECURSE LtbEms_SHADER_INCLUDES
  LIST_DIRECTORIES false
  CONFIGURE_DEPENDS
  ${CMAKE_CURRENT_LIST_DIR}/*.glsl
)

file( MAKE_DIRECTORY ${LTB_EMS_SPIRV_DIR} )

# Generate the SPIR-V file for each shader (in the build directory). Ray tracing
# shaders need SPIR-V 1.4, which glslc only writes for Vulkan 1.2 and up, so every
# shader targets Vulkan 1.2.
set( LtbEms_SPIRV_FILES )
foreach( SHADER_FILE ${LtbEms_SHADERS} )
  get_filename_component( SHADER_NAME ${SHADER_FILE} NAME )
  set( SPIRV_FILE ${LTB_EMS_SPIRV_DIR}/${SHADER_NAME}.spv )

  add_custom_command(
    OUTPUT ${SPIRV_FILE}
    COMMAND $<TARGET_FILE:Vulkan::glslc>
    ARGS --target-env=vulkan1.2 -I ${CMAKE_CURRENT_LIST_DIR} ${SHADER_FILE} -o ${SPIRV_FILE}
    DEPENDS ${SHADER_FILE} ${LtbEms_SHADER_INCLUDES}
    COMMENT "Compiling ${SHADER_NAME}"
    VERBATIM
  )

  list( APPEND LtbEms_SPIRV_FILES ${SPIRV_FILE} )
endforeach()

add_custom_target(
  ltb_ems_generate_spirv
  DEPENDS ${LtbEms_SPIRV_FILES}
)
