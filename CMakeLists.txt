cmake_minimum_required(VERSION 3.24)
project(metaorder_impact VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

option(IMPACT_BUILD_TESTS "Build unit tests" ON)
option(IMPACT_WERROR "Treat warnings as errors" OFF)

add_library(impact
  src/detail/fft.cpp
  src/io.cpp
  src/reconstruct.cpp
  src/measure.cpp
  src/estimate.cpp
  src/grouping.cpp
  src/stylized.cpp
  src/nulls.cpp
  src/sim/flow.cpp
  src/sim/propagator.cpp
  src/sim/latent_book.cpp
  src/data/binance.cpp
)
add_library(impact::impact ALIAS impact)

target_include_directories(impact PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_compile_options(impact PRIVATE
  -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Wold-style-cast
  $<$<BOOL:${IMPACT_WERROR}>:-Werror>)

# Fast math is deliberately NOT enabled: reproducibility across seeds and
# platforms matters more than the last few percent of speed.

foreach(app run_validation run_methods run_seeds run_latent run_identification run_psi run_estimators run_checks run_binance)
  add_executable(${app} apps/${app}.cpp)
  target_link_libraries(${app} PRIVATE impact)
endforeach()

if(IMPACT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
