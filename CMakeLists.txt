# The engine alone. It has no dependencies besides a C++17 compiler.
# The same file builds it natively and, through emcmake, for WebAssembly.

cmake_minimum_required(VERSION 3.16)
project(WebVM CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(webvm STATIC
  engine/src/builder.cpp
  engine/src/constraints.cpp
  engine/src/driver.cpp
  engine/src/force.cpp
  engine/src/force_area.cpp
  engine/src/force_compute.cpp
  engine/src/force_margin.cpp
  engine/src/force_perimeter.cpp
  engine/src/force_propulsion.cpp
  engine/src/growth.cpp
  engine/src/integrator_brownian.cpp
  engine/src/simulation.cpp
  engine/src/snapshot.cpp
  engine/src/topology.cpp
  engine/src/voronoi.cpp)
target_include_directories(webvm PUBLIC engine/src)
target_compile_options(webvm PRIVATE -Wall -Wextra)

if(EMSCRIPTEN)
  target_compile_options(webvm PUBLIC -fwasm-exceptions)
  target_link_options(webvm PUBLIC -fwasm-exceptions -sALLOW_MEMORY_GROWTH=1)
endif()

enable_testing()
add_executable(webvm_tests
  engine/tests/main.cpp
  engine/tests/test_activity.cpp
  engine/tests/test_builders.cpp
  engine/tests/test_editing.cpp
  engine/tests/test_mechanics.cpp
  engine/tests/test_robustness.cpp
  engine/tests/test_topology.cpp)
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
endif()
