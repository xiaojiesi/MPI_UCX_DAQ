if (TRANSPORT STREQUAL "VERBS")

set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_SOURCE_DIR}/transport/")
find_package (RDMA REQUIRED)

include_directories(
  ${LSEB_SOURCE_DIR}
  ${RDMA_INCLUDE_DIRS}
)

add_library(
  transport
  verbs/socket.cpp
  verbs/acceptor.cpp
  verbs/connector.cpp
)

target_link_libraries(
  transport
  -libverbs
  ${RDMA_LIBRARIES}
)

add_executable(
  show_devices_attr
  verbs/show_devices_attr.cpp
)

target_link_libraries(
  show_devices_attr
  -libverbs
  ${RDMA_LIBRARIES}
)

elseif (TRANSPORT STREQUAL "FI_VERBS" OR TRANSPORT STREQUAL "FI_TCP")

set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_SOURCE_DIR}/transport/")
find_package (LibFabric REQUIRED)

add_library(
  transport
  libfabric/socket.cpp
  libfabric/acceptor.cpp
  libfabric/connector.cpp
  libfabric/domain.cpp
  libfabric/shared.cpp)

target_include_directories(
  transport
  PUBLIC
  ${LSEB_SOURCE_DIR}
  ${LIBFABRIC_INCLUDE_DIRS}
)

target_link_libraries(
  transport
  ${LIBFABRIC_LIBRARIES}
)

add_executable(
  show_devices_attr
  libfabric/show_devices_attr.cpp
)

target_include_directories(
  show_devices_attr
  PUBLIC
  ${LIBFABRIC_INCLUDE_DIRS}
)

target_link_libraries(
  show_devices_attr
  ${LIBFABRIC_LIBRARIES}
)

elseif (TRANSPORT STREQUAL "MPI_UCX")

find_package(MPI REQUIRED)

include_directories(
  ${LSEB_SOURCE_DIR}
  ${MPI_CXX_INCLUDE_PATH}
)

add_library(
  transport
  mpi_ucx/socket.cpp
  mpi_ucx/acceptor.cpp
  mpi_ucx/connector.cpp
)

target_include_directories(
  transport
  PUBLIC
  ${LSEB_SOURCE_DIR}
  ${MPI_CXX_INCLUDE_PATH}
)

target_link_libraries(
  transport
  ${MPI_CXX_LIBRARIES}
)

if(MPI_CXX_COMPILE_FLAGS)
  set_target_properties(transport PROPERTIES
    COMPILE_FLAGS "${MPI_CXX_COMPILE_FLAGS}")
endif()

if(MPI_CXX_LINK_FLAGS)
  set_target_properties(transport PROPERTIES
    LINK_FLAGS "${MPI_CXX_LINK_FLAGS}")
endif()

else()
    message(FATAL_ERROR "The variable TRANSPORT is not properly set. Use one of: VERBS, FI_VERBS, FI_TCP, MPI_UCX")
    # exit due to fatal error
endif()

MESSAGE(STATUS "Using ${TRANSPORT} transport layer")