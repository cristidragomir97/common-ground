cmake_minimum_required(VERSION 3.16)
project(bento_core LANGUAGES C CXX)
add_library(bento_core STATIC src/node.cpp src/subjects.cpp src/runtime.cpp src/transport.cpp
    third_party/libcanard/canard.c third_party/o1heap/o1heap.c)
target_compile_features(bento_core PUBLIC cxx_std_17 PRIVATE c_std_11)
target_include_directories(bento_core PUBLIC include generated third_party/libcanard third_party/o1heap)
set_target_properties(bento_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
