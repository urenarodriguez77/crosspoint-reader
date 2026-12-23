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

add_executable(WorldAppTest
  WorldAppTest.cpp
  ${REPO_ROOT}/ports/t002-worlds/src/Canvas.cpp
  ${REPO_ROOT}/ports/t002-worlds/src/Editor.cpp
  ${REPO_ROOT}/ports/t002-worlds/src/WorldApp.cpp
  ${REPO_ROOT}/lib/WorldCore/World.cpp
  ${REPO_ROOT}/lib/WorldCore/WorldMap.cpp
  ${REPO_ROOT}/lib/WorldCore/WorldStore.cpp
  ${REPO_ROOT}/lib/EpdFont/EpdFont.cpp
  ${REPO_ROOT}/lib/Utf8/Utf8.cpp
)

target_include_directories(WorldAppTest PRIVATE
  ${REPO_ROOT}/ports/t002-worlds/src
  ${REPO_ROOT}/lib/WorldCore
  ${REPO_ROOT}/lib/EpdFont
  ${REPO_ROOT}/lib/Utf8
  ${REPO_ROOT}/src/activities/planner
)

target_link_libraries(WorldAppTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(WorldAppTest)
