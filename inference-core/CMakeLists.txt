cmake_minimum_required(VERSION 3.15)
project(KOS_InferenceCore)

set(CMAKE_CXX_STANDARD 17)

include_directories(include)

add_executable(infer src/main.cpp)