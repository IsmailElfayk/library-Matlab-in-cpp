cmake_minimum_required(VERSION 3.20)
project(matlab VERSION 1.2.1 LANGUAGES CXX)

# Nombre de threads par défaut pour un programme (serveur partagé)
set(MATLAB_DEFAULT_THREADS 16 CACHE STRING "Threads BLAS/OpenMP par défaut")
option(MATLAB_NATIVE "Optimiser pour le processeur de cette machine (-march=native)" ON)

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

add_library(matlab SHARED
  src/core.cpp src/setops.cpp src/linsolve.cpp src/optim.cpp src/numerics.cpp
  src/io.cpp src/plot.cpp src/vtk.cpp src/extras.cpp)
set_target_properties(matlab PROPERTIES VERSION ${PROJECT_VERSION} SOVERSION 1)
target_include_directories(matlab PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_include_directories(matlab PRIVATE ${SUITESPARSE_INC} ${AMGCL_INC} ${MATIO_INCLUDE_DIRS})
target_compile_definitions(matlab PRIVATE
  MATLAB_VERSION="${PROJECT_VERSION}" MATLAB_DEFAULT_THREADS=${MATLAB_DEFAULT_THREADS})
target_compile_options(matlab PRIVATE -O3 -Wall -Wno-unused-parameter -Wno-deprecated-declarations)
if(MATLAB_NATIVE)
  target_compile_options(matlab PRIVATE -march=native)
endif()
target_link_libraries(matlab
  PUBLIC ${ARMADILLO_LIBRARIES} OpenMP::OpenMP_CXX
  PRIVATE Eigen3::Eigen highs::highs ${MATIO_LIBRARIES}
          ${SPQR_LIB} ${UMFPACK_LIB} ${CHOLMOD_LIB} ${SSCONFIG_LIB} dl)

include(GNUInstallDirs)
install(TARGETS matlab LIBRARY DESTINATION lib)
install(FILES include/matlab.hpp DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY include/matlab DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
configure_file(tools/matlab-c++.in ${CMAKE_CURRENT_BINARY_DIR}/matlab-c++ @ONLY)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/matlab-c++ DESTINATION ${CMAKE_INSTALL_BINDIR})
configure_file(tools/matlab.pc.in ${CMAKE_CURRENT_BINARY_DIR}/matlab.pc @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/matlab.pc DESTINATION lib/pkgconfig)

# Tests
enable_testing()
add_executable(test_matlab tests/test_matlab.cpp)
target_link_libraries(test_matlab matlab)
add_test(NAME test_matlab COMMAND test_matlab)
add_executable(test_extras tests/test_extras.cpp)
target_link_libraries(test_extras matlab)
add_test(NAME test_extras COMMAND test_extras)
