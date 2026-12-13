# ##############################################################################
# A Logan Thomas Barnes project
# ##############################################################################
file(
  GLOB_RECURSE
  LtbEms_TEST_SOURCE_FILES
  LIST_DIRECTORIES
  false
  CONFIGURE_DEPENDS
  ${CMAKE_CURRENT_LIST_DIR}/*.cpp
)

add_executable(
  ems-tests
  ${LtbEms_TEST_SOURCE_FILES}
)
target_link_libraries(
  ems-tests
  PRIVATE
  LtbEms::LtbEms
  GTest::gtest_main
)

gtest_discover_tests( ems-tests )
