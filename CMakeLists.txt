cmake_minimum_required(VERSION 3.20)

project(AegisIO LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)

add_library(aegisio STATIC
    src/unique_fd.cpp
    src/io_utils.cpp
    src/epoll_poller.cpp
)

target_compile_features(aegisio PUBLIC cxx_std_20)

target_include_directories(aegisio
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_options(aegisio
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)

add_executable(echo_server
    examples/echo/main.cpp
)

target_link_libraries(echo_server PRIVATE aegisio)

target_compile_options(echo_server
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)