cmake_minimum_required(VERSION 3.10)
project(mpi_lseb_demo CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(MPI REQUIRED)

add_executable(mpi_lseb_demo
  src/main.cpp
  src/ru.hpp
  src/bu.hpp
)

target_include_directories(mpi_lseb_demo PRIVATE
  ${MPI_CXX_INCLUDE_PATH}
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(mpi_lseb_demo
  ${MPI_CXX_LIBRARIES}
)

if(MPI_CXX_COMPILE_FLAGS)
  set_target_properties(mpi_lseb_demo PROPERTIES
    COMPILE_FLAGS "${MPI_CXX_COMPILE_FLAGS}")
endif()

if(MPI_CXX_LINK_FLAGS)
  set_target_properties(mpi_lseb_demo PROPERTIES
    LINK_FLAGS "${MPI_CXX_LINK_FLAGS}")
endif()

