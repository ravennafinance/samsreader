add_executable(ReadingChallengeTest
  ReadingChallengeTest.cpp
  ${REPO_ROOT}/lib/ReadingChallenge/ChallengeCore.cpp
)

target_include_directories(ReadingChallengeTest PRIVATE
  ${REPO_ROOT}/lib/ReadingChallenge
)

target_link_libraries(ReadingChallengeTest PRIVATE
  crosspoint_test_common
  GTest::gtest_main
)

gtest_discover_tests(ReadingChallengeTest)
