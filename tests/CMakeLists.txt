# ##############################################################################
# A Logan Thomas Barnes project
# ##############################################################################

# Creates one test executable from every `.cpp` file under `directory` and registers each
# test case with CTest under `label`:
#
#   unit: CPU only, always runnable.                       `ctest -L unit`
#   gpu:  needs a GPU that can trace rays (skips if none). `ctest -L gpu`
function( ltb_ems_add_test_suite directory label )
  file(
    GLOB_RECURSE
    ${directory}_TEST_SOURCES
    LIST_DIRECTORIES
    false
    CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_LIST_DIR}/${directory}/*.cpp
  )

  set( target ems-${directory}-tests )

  add_executable(
    ${target}
    ${${directory}_TEST_SOURCES}
  )
  target_link_libraries(
    ${target}
    PRIVATE
    LtbEms::LtbEms
    GTest::gtest_main
  )
  target_include_directories(
    ${target}
    PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/${directory}
  )
  target_compile_definitions(
    ${target}
    PRIVATE
    LTB_EMS_TEST_DATA_DIR="${CMAKE_CURRENT_LIST_DIR}/data"
  )
  gtest_discover_tests(
    ${target}
    PROPERTIES
    LABELS
    ${label}
  )
endfunction()

ltb_ems_add_test_suite( unit unit )
ltb_ems_add_test_suite( gpu gpu )
