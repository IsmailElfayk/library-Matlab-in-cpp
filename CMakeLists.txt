cmake_minimum_required(VERSION 3.20)
project(lmasi VERSION 1.0.0 LANGUAGES CXX)

# Nombre de threads par défaut pour un programme (serveur partagé)
set(LMASI_DEFAULT_THREADS 16 CACHE STRING "Threads BLAS/OpenMP par défaut")
option(LMASI_NATIVE "Optimiser pour le processeur de cette machine (-march=native)" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Armadillo REQUIRED)
find_package(OpenMP REQUIRED)
find_package(Eigen3 3.4 REQUIRED NO_MODULE)
find_package(highs REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(MATIO REQUIRED matio)

find_library(CHOLMOD_LIB cholmod REQUIRED)
find_library(UMFPACK_LIB umfpack REQUIRED)
find_library(SPQR_LIB spqr REQUIRED)
find_library(SSCONFIG_LIB suitesparseconfig REQUIRED)
find_path(SUITESPARSE_INC cholmod.h PATH_SUFFIXES suitesparse REQUIRED)
find_path(AMGCL_INC amgcl/amg.hpp REQUIRED)

add_library(lmasi SHARED
  src/core.cpp src/linsolve.cpp src/optim.cpp src/numerics.cpp
  src/io.cpp src/plot.cpp src/vtk.cpp)
set_target_properties(lmasi PROPERTIES VERSION ${PROJECT_VERSION} SOVERSION 1)
target_include_directories(lmasi PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_include_directories(lmasi PRIVATE ${SUITESPARSE_INC} ${AMGCL_INC} ${MATIO_INCLUDE_DIRS})
target_compile_definitions(lmasi PRIVATE
  LMASI_VERSION="${PROJECT_VERSION}" LMASI_DEFAULT_THREADS=${LMASI_DEFAULT_THREADS})
target_compile_options(lmasi PRIVATE -O3 -Wall -Wno-unused-parameter -Wno-deprecated-declarations)
if(LMASI_NATIVE)
  target_compile_options(lmasi PRIVATE -march=native)
endif()
target_link_libraries(lmasi
  PUBLIC ${ARMADILLO_LIBRARIES} OpenMP::OpenMP_CXX
  PRIVATE Eigen3::Eigen highs::highs ${MATIO_LIBRARIES}
          ${SPQR_LIB} ${UMFPACK_LIB} ${CHOLMOD_LIB} ${SSCONFIG_LIB} dl)

include(GNUInstallDirs)
install(TARGETS lmasi LIBRARY DESTINATION lib)
install(FILES include/lmasi.hpp DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY include/lmasi DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
configure_file(tools/lmasi-c++.in ${CMAKE_CURRENT_BINARY_DIR}/lmasi-c++ @ONLY)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/lmasi-c++ DESTINATION ${CMAKE_INSTALL_BINDIR})
configure_file(tools/lmasi.pc.in ${CMAKE_CURRENT_BINARY_DIR}/lmasi.pc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/lmasi.pc DESTINATION lib/pkgconfig)

# Tests
enable_testing()
add_executable(test_lmasi tests/test_lmasi.cpp)
target_link_libraries(test_lmasi lmasi)
add_test(NAME test_lmasi COMMAND test_lmasi)
