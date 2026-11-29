cmake_minimum_required(VERSION 3.14)
project(benchmark_spann LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(USEARCH_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/../include")

find_package(hdf5 CONFIG REQUIRED)

add_executable(benchmark_spann src/benchmark.cpp)
target_include_directories(benchmark_spann PRIVATE ${USEARCH_INCLUDE})
target_link_libraries(benchmark_spann PRIVATE hdf5::hdf5-shared)
