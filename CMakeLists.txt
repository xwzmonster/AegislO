# add_executable(channel_test …): 定义要编译出来的可执行程序
# add_test(NAME channel_test COMMAND channel_test): 告诉CTest: 有一项测试, 需要运行这个程序
# NAME 后面是测试名称, COMMAND 后面是运行目标
# 这里两者取相同名字; CMake 会把 COMMAND 中的可执行目标转换成实际程序路径, 因此不用写死 build/cmake/channel_test

cmake_minimum_required(VERSION 3.20)

project(AegisIO LANGUAGES CXX)

enable_testing()

set(CMAKE_CXX_EXTENSIONS OFF)

add_library(aegisio STATIC
    src/unique_fd.cpp
    src/io_utils.cpp
    src/epoll_poller.cpp
    src/channel.cpp
    src/event_loop.cpp
    src/buffer.cpp
    src/acceptor.cpp
)

target_compile_features(
    aegisio 
    PUBLIC 
    cxx_std_20
)

target_include_directories(
    aegisio
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_options(
    aegisio
    PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

add_executable(
    echo_server
    examples/echo/main.cpp
)

target_link_libraries(echo_server PRIVATE aegisio)

target_compile_options(
    echo_server
    PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

add_executable(
    channel_test
    tests/channel_test.cpp
)
target_link_libraries(
    channel_test
    PRIVATE
    aegisio
)
target_compile_options(
    channel_test
    PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

add_executable(
    event_loop_test
    tests/event_loop_test.cpp
)
target_link_libraries(
    event_loop_test 
    PRIVATE
    aegisio
)
target_compile_options(
    event_loop_test
    PRIVATE
    -Wall 
    -Wextra 
    -Wpedantic
)

add_executable(
    event_loop_lifecycle_test
    tests/event_loop_lifecycle_test.cpp
)
target_link_libraries(
    event_loop_lifecycle_test
    PRIVATE
    aegisio
)
target_compile_options(
    event_loop_lifecycle_test
    PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

add_test(
    NAME channel_test 
    COMMAND channel_test
)
add_test(
    NAME event_loop_test 
    COMMAND event_loop_test
)
add_test(
    NAME event_loop_lifecycle_test 
    COMMAND event_loop_lifecycle_test
)

add_executable(
    buffer_test
    tests/buffer_test.cpp
)
target_link_libraries(
    buffer_test
    PRIVATE
    aegisio
)
target_compile_options(
    buffer_test
    PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

add_test(
    NAME buffer_test
    COMMAND buffer_test
)

set_tests_properties(
    channel_test
    event_loop_test
    event_loop_lifecycle_test
    buffer_test
    PROPERTIES TIMEOUT 5
)

target_compile_definitions(aegisio PRIVATE _GNU_SOURCE)

add_executable(acceptor_test tests/acceptor_test.cpp)
target_link_libraries(acceptor_test PRIVATE aegisio)
target_compile_options(acceptor_test PRIVATE -Wall -Wextra -Wpedantic)
target_link_options(
    acceptor_test 
    PRIVATE
    "LINKER:--wrap=accept4"
    "LINKER:--wrap=epoll_ctl"
)

add_test(NAME acceptor_test COMMAND acceptor_test)
set_tests_properties(acceptor_test PROPERTIES TIMEOUT 15)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_test(NAME echo_integration
    COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_echo_integration.py
        --server $<TARGET_FILE:echo_server>
)
set_tests_properties(echo_integration
    PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE
)
