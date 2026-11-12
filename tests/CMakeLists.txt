include(FetchContent)

# Pinned: reproducible builds.
FetchContent_Declare(googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.17.0
  GIT_SHALLOW TRUE
  EXCLUDE_FROM_ALL
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(impact_tests
  test_smoke.cpp
  test_fft.cpp
  test_propagator.cpp
  test_oracle_recovery.cpp
  test_reconstruct.cpp
  test_latent_book.cpp
  test_measurement.cpp
  test_methods.cpp
  test_binance.cpp
)
target_link_libraries(impact_tests PRIVATE impact GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(impact_tests)
