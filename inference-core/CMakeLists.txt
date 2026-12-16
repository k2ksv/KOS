cmake_minimum_required(VERSION 3.20)
project(KOS_InferenceCore VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_library(kos_inference src/inference.cpp)
target_include_directories(kos_inference PUBLIC include)

add_executable(infer src/main.cpp)
target_include_directories(infer PRIVATE include)
target_link_libraries(infer PRIVATE kos_inference)
target_compile_definitions(infer PRIVATE
    KOS_MODEL_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../models/lin-reg-v1.json"
)

add_library(kos_network
    src/framing.cpp
    src/node_server.cpp
    src/node_client.cpp
    src/inference_worker.cpp
)
target_include_directories(kos_network PUBLIC include)
target_link_libraries(kos_network PUBLIC Threads::Threads kos_inference)

add_executable(kos-node src/node_main.cpp)
target_link_libraries(kos-node PRIVATE kos_network)

configure_file(web/index.html ${CMAKE_CURRENT_BINARY_DIR}/web-demo.html COPYONLY)
add_executable(kos-web-demo src/web_demo.cpp)
target_link_libraries(kos-web-demo PRIVATE kos_network)
target_compile_definitions(kos-web-demo PRIVATE
    KOS_WEB_DEMO_HTML_PATH="${CMAKE_CURRENT_BINARY_DIR}/web-demo.html"
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    foreach(target infer kos_inference kos_network kos-node kos-web-demo)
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
    target_compile_definitions(kos-network-tests PRIVATE
        KOS_TEST_MODEL_PATH="${CMAKE_CURRENT_SOURCE_DIR}/../models/lin-reg-v1.json"
    )
    add_test(NAME kos-network-tests COMMAND kos-network-tests)
    set_tests_properties(kos-network-tests PROPERTIES TIMEOUT 20)
endif()