cmake_minimum_required(VERSION 3.20)
project(KOS_InferenceCore VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_executable(infer src/main.cpp)
target_include_directories(infer PRIVATE include)

add_library(kos_network
    src/framing.cpp
    src/node_server.cpp
    src/node_client.cpp
)
target_include_directories(kos_network PUBLIC include)
target_link_libraries(kos_network PUBLIC Threads::Threads)

add_executable(kos-node src/node_main.cpp)
target_link_libraries(kos-node PRIVATE kos_network)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    foreach(target infer kos_network kos-node)
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endforeach()
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(kos-network-tests tests/network_tests.cpp)
    target_link_libraries(kos-network-tests PRIVATE kos_network)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(kos-network-tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME kos-network-tests COMMAND kos-network-tests)
    set_tests_properties(kos-network-tests PROPERTIES TIMEOUT 20)
endif()