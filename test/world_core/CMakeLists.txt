add_executable(WorldCoreTest
  WorldCoreTest.cpp
  ${REPO_ROOT}/lib/WorldCore/World.cpp
  ${REPO_ROOT}/lib/WorldCore/WorldMap.cpp
  ${REPO_ROOT}/lib/WorldCore/WorldStore.cpp
)

target_link_libraries(WorldCoreTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(WorldCoreTest)
