cmake_minimum_required(VERSION 3.16)
project(nng_qnx_rt_bench C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)

add_executable(nng_qnx_rt_bench nng_qnx_rt_bench.c)
target_include_directories(nng_qnx_rt_bench PRIVATE "${NNG_INCLUDE_DIR}")
target_link_libraries(nng_qnx_rt_bench PRIVATE "${NNG_LIBRARY}" Threads::Threads m)
if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
    target_link_libraries(nng_qnx_rt_bench PRIVATE socket)
endif()
