# add_executable(channel_test …): 定义要编译出来的可执行程序
# add_test(NAME channel_test COMMAND channel_test): 告诉CTest: 有一项测试, 需要运行这个程序
# NAME 后面是测试名称, COMMAND 后面是运行目标
# 这里两者取相同名字; CMake 会把 COMMAND 中的可执行目标转换成实际程序路径, 因此不用写死 build/cmake/channel_test

cmake_minimum_required(VERSION 3.20)

project(AegisIO LANGUAGES CXX)

enable_testing()
find_package(Threads REQUIRED)

set(CMAKE_CXX_EXTENSIONS OFF)

set(AEGISIO_SANITIZER "" CACHE STRING "Sanitizer mode: address-undefined or thread")
set_property(CACHE AEGISIO_SANITIZER PROPERTY STRINGS "" address-undefined thread)
if(AEGISIO_SANITIZER)
    if(AEGISIO_SANITIZER STREQUAL "address-undefined")
        set(sanitize address,undefined)
    elseif(AEGISIO_SANITIZER STREQUAL "thread")
        set(sanitize thread)
    else()
        message(FATAL_ERROR "Unknown AEGISIO_SANITIZER=${AEGISIO_SANITIZER}")
    endif()
    add_compile_options(-fsanitize=${sanitize} -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=${sanitize})
endif()

add_library(aegisio STATIC
    src/unique_fd.cpp
    src/io_utils.cpp
    src/epoll_poller.cpp
    src/channel.cpp
    src/event_loop.cpp
    src/event_loop_thread_pool.cpp
    src/buffer.cpp
    src/acceptor.cpp
    src/tcp_connection.cpp
    src/tcp_server.cpp
    src/resp_parser.cpp
    src/metrics.cpp
    src/buffer_budget.cpp
)

target_link_libraries(aegisio PUBLIC Threads::Threads)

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

add_executable(tcp_connection_test tests/tcp_connection_test.cpp)
target_link_libraries(tcp_connection_test PRIVATE aegisio)
target_link_options(tcp_connection_test PRIVATE "LINKER:--wrap=send")
add_test(NAME tcp_connection_test COMMAND tcp_connection_test)
set_tests_properties(tcp_connection_test PROPERTIES TIMEOUT 10)

add_executable(event_loop_async_test tests/event_loop_async_test.cpp)
target_link_libraries(event_loop_async_test PRIVATE aegisio)
add_test(NAME event_loop_async_test COMMAND event_loop_async_test)
set_tests_properties(event_loop_async_test PROPERTIES TIMEOUT 10)

add_library(observekv_store STATIC apps/observekv/kv_store.cpp)
target_include_directories(observekv_store PUBLIC apps/observekv)
target_compile_features(observekv_store PUBLIC cxx_std_20)
target_link_libraries(observekv_store PUBLIC Threads::Threads)
target_compile_options(observekv_store PRIVATE -Wall -Wextra -Wpedantic)

add_executable(observekv apps/observekv/main.cpp)
target_link_libraries(observekv PRIVATE aegisio observekv_store)
target_compile_options(observekv PRIVATE -Wall -Wextra -Wpedantic)

add_executable(resp_parser_test tests/resp_parser_test.cpp)
target_link_libraries(resp_parser_test PRIVATE aegisio)
add_executable(kv_store_test tests/kv_store_test.cpp)
target_link_libraries(kv_store_test PRIVATE observekv_store)
add_test(NAME resp_parser_test COMMAND resp_parser_test)
add_test(NAME kv_store_test COMMAND kv_store_test)
add_test(NAME observekv_integration
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/observekv_integration.py $<TARGET_FILE:observekv>)
set_tests_properties(resp_parser_test kv_store_test observekv_integration PROPERTIES TIMEOUT 20)

add_executable(metrics_test tests/metrics_test.cpp)
target_link_libraries(metrics_test PRIVATE aegisio)
add_test(NAME metrics_test COMMAND metrics_test)
add_executable(buffer_budget_test tests/buffer_budget_test.cpp)
target_link_libraries(buffer_budget_test PRIVATE aegisio)
add_test(NAME buffer_budget_test COMMAND buffer_budget_test)
set_tests_properties(metrics_test buffer_budget_test PROPERTIES TIMEOUT 10)

add_test(NAME observekv_limits
    COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/observekv_limits.py $<TARGET_FILE:observekv>)
set_tests_properties(observekv_limits PROPERTIES TIMEOUT 20)

option(AEGISIO_BUILD_FUZZER "Build the Clang/libFuzzer RESP2 target" OFF)
if(AEGISIO_BUILD_FUZZER)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR AEGISIO_SANITIZER)
        message(FATAL_ERROR "Use Clang and leave AEGISIO_SANITIZER empty for the fuzz target")
    endif()
    add_executable(resp_parser_fuzz tests/fuzz/resp_parser_fuzz.cpp src/resp_parser.cpp)
    target_include_directories(resp_parser_fuzz PRIVATE include)
    target_compile_features(resp_parser_fuzz PRIVATE cxx_std_20)
    target_compile_options(resp_parser_fuzz PRIVATE
        -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
    target_link_options(resp_parser_fuzz PRIVATE -fsanitize=fuzzer,address,undefined)
endif()
