# The engine alone. It needs a C++17 compiler and the headers of Eigen 3.
# The same file builds it natively and, through emcmake, for WebAssembly.

cmake_minimum_required(VERSION 3.16)
project(WebVM CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Eigen solves the equations of wet friction. It has nothing to compile, so one copy serves both builds.
# Emscripten only looks in its own folders, so the usual ones are listed here, and the one next to CMake.
get_filename_component(cmake_prefix "${CMAKE_COMMAND}/../.." ABSOLUTE)
find_path(EIGEN3_INCLUDE_DIR Eigen/SparseCholesky PATH_SUFFIXES eigen3 NO_CMAKE_FIND_ROOT_PATH
  HINTS $ENV{CONDA_PREFIX}/include
  PATHS ${cmake_prefix}/include /opt/homebrew/include /usr/local/include /usr/include)
if(NOT EIGEN3_INCLUDE_DIR)
  message(FATAL_ERROR "Eigen 3 was not found. Install it (brew install eigen, conda install eigen, apt install libeigen3-dev) or set EIGEN3_INCLUDE_DIR.")
endif()

add_library(webvm STATIC
  engine/src/builder.cpp
  engine/src/centre_model.cpp
  engine/src/constraints.cpp
  engine/src/driver.cpp
  engine/src/flow.cpp
  engine/src/force.cpp
  engine/src/force_area.cpp
  engine/src/force_compute.cpp
  engine/src/force_margin.cpp
  engine/src/force_nematic.cpp
  engine/src/force_perimeter.cpp
  engine/src/force_propulsion.cpp
  engine/src/force_repulsion.cpp
  engine/src/graner.cpp
  engine/src/growth.cpp
  engine/src/integrator_brownian.cpp
  engine/src/myosin.cpp
  engine/src/order.cpp
  engine/src/region.cpp
  engine/src/relaxer.cpp
  engine/src/shear.cpp
  engine/src/simulation.cpp
  engine/src/snapshot.cpp
  engine/src/topology.cpp
  engine/src/voronoi.cpp
  engine/src/wet_friction.cpp)
target_include_directories(webvm PUBLIC engine/src)
target_include_directories(webvm SYSTEM PRIVATE ${EIGEN3_INCLUDE_DIR})
# Only the parts of Eigen under the Mozilla Public License 2.0
target_compile_definitions(webvm PRIVATE EIGEN_MPL2_ONLY)
target_compile_options(webvm PRIVATE -Wall -Wextra)

if(EMSCRIPTEN)
  target_compile_options(webvm PUBLIC -fwasm-exceptions)
  # Eigen puts work arrays of up to 128 kB on the stack, twice of what there is by default.
  target_link_options(webvm PUBLIC -fwasm-exceptions -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB)
endif()

enable_testing()
add_executable(webvm_tests
  engine/tests/main.cpp
  engine/tests/test_activity.cpp
  engine/tests/test_builders.cpp
  engine/tests/test_centres.cpp
  engine/tests/test_editing.cpp
  engine/tests/test_flow.cpp
  engine/tests/test_mechanics.cpp
  engine/tests/test_nematic.cpp
  engine/tests/test_order.cpp
  engine/tests/test_robustness.cpp
  engine/tests/test_shear.cpp
  engine/tests/test_topology.cpp
  engine/tests/test_wet.cpp)
target_link_libraries(webvm_tests webvm)
target_compile_options(webvm_tests PRIVATE -Wall -Wextra)
foreach(part RANGE 15)
  add_test(NAME engine_${part} COMMAND webvm_tests ${part} 16)
endforeach()

if(EMSCRIPTEN)
  target_link_options(webvm_tests PRIVATE -sEXIT_RUNTIME=1)

  # The module for the web page: webvm.mjs and webvm.wasm.
  add_executable(webvm_module engine/bindings/bindings.cpp)
  set_target_properties(webvm_module PROPERTIES OUTPUT_NAME webvm SUFFIX .mjs)
  target_link_libraries(webvm_module webvm embind)
  target_link_options(webvm_module PRIVATE
    -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createWebVM -sENVIRONMENT=web,worker,node -sFILESYSTEM=0)
else()
  add_executable(export_case engine/tests/export_case.cpp)
  target_link_libraries(export_case webvm)
  add_executable(centres_case engine/tests/centres_case.cpp)
  target_link_libraries(centres_case webvm)
endif()
