cmake_minimum_required(VERSION 3.20)
project(KOS_InferenceCore VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)
find_package(Protobuf REQUIRED)
find_package(gRPC CONFIG REQUIRED)

set(KOS_PROTO_FILE "${CMAKE_CURRENT_SOURCE_DIR}/../proto/node.proto")
set(KOS_PROTO_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${KOS_PROTO_GENERATED_DIR}")

add_custom_command(
    OUTPUT
        "${KOS_PROTO_GENERATED_DIR}/node.pb.cc"
        "${KOS_PROTO_GENERATED_DIR}/node.pb.h"
        "${KOS_PROTO_GENERATED_DIR}/node.grpc.pb.cc"
        "${KOS_PROTO_GENERATED_DIR}/node.grpc.pb.h"
    COMMAND protobuf::protoc
    ARGS
        --proto_path "${CMAKE_CURRENT_SOURCE_DIR}/../proto"
        --cpp_out "${KOS_PROTO_GENERATED_DIR}"
        --grpc_out "${KOS_PROTO_GENERATED_DIR}"
        --plugin=protoc-gen-grpc=$<TARGET_FILE:gRPC::grpc_cpp_plugin>
        "${KOS_PROTO_FILE}"
    DEPENDS "${KOS_PROTO_FILE}" protobuf::protoc gRPC::grpc_cpp_plugin
    VERBATIM
)

add_library(kos_node_proto
    "${KOS_PROTO_GENERATED_DIR}/node.pb.cc"
    "${KOS_PROTO_GENERATED_DIR}/node.grpc.pb.cc"
)
target_include_directories(kos_node_proto PUBLIC "${KOS_PROTO_GENERATED_DIR}")
target_link_libraries(kos_node_proto PUBLIC protobuf::libprotobuf gRPC::grpc++)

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
    src/node_agent.cpp
    src/node_hardware.cpp
)
target_include_directories(kos_network PUBLIC include)
target_link_libraries(kos_network PUBLIC
    Threads::Threads
    kos_inference
    kos_node_proto
)

add_executable(kos-node src/node_main.cpp)
target_link_libraries(kos-node PRIVATE kos_network)

configure_file(web/index.html ${CMAKE_CURRENT_BINARY_DIR}/web-demo.html COPYONLY)
add_executable(kos-web-demo src/web_demo.cpp)
target_link_libraries(kos-web-demo PRIVATE kos_network)
target_compile_definitions(kos-web-demo PRIVATE
    KOS_WEB_DEMO_HTML_PATH="${CMAKE_CURRENT_BINARY_DIR}/web-demo.html"
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    foreach(target infer kos_inference kos_network kos_node_proto kos-node kos-web-demo)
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