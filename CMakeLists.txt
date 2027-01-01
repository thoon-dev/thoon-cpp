cmake_minimum_required(VERSION 3.16)
project(thoon_sdk LANGUAGES CXX)

add_library(thoon_sdk INTERFACE)
add_library(Thoon::thoon ALIAS thoon_sdk)
target_include_directories(thoon_sdk INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_features(thoon_sdk INTERFACE cxx_std_17)

if(PROJECT_IS_TOP_LEVEL OR (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR))
  include(CTest)
  if(BUILD_TESTING)
    add_executable(thoon_cpp_test tests/thoon_test.cpp)
    target_link_libraries(thoon_cpp_test PRIVATE Thoon::thoon)
    if(MSVC)
      target_compile_options(thoon_cpp_test PRIVATE /W4 /WX)
    else()
      target_compile_options(thoon_cpp_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME thoon_cpp_test COMMAND thoon_cpp_test)
  endif()
endif()
