cmake_minimum_required(VERSION 3.16)
project(thoon_sdk LANGUAGES CXX)

add_library(thoon_sdk INTERFACE)
target_include_directories(thoon_sdk INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(thoon_sdk INTERFACE cxx_std_17)

enable_testing()
add_executable(thoon_cpp_test tests/thoon_test.cpp)
target_link_libraries(thoon_cpp_test PRIVATE thoon_sdk)
add_test(NAME thoon_cpp_test COMMAND thoon_cpp_test)
