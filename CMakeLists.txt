cmake_minimum_required(VERSION 3.16)
project(thoon_sdk
  VERSION 0.1.0
  DESCRIPTION "Header-only zero-dependency Thoon update, changelog, and Crash Guard SDK for C++17"
  HOMEPAGE_URL "https://docs.thoon.dev"
  LANGUAGES CXX
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

add_library(thoon_sdk INTERFACE)
add_library(Thoon::thoon ALIAS thoon_sdk)
set_target_properties(thoon_sdk PROPERTIES EXPORT_NAME thoon)
target_include_directories(thoon_sdk INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_compile_features(thoon_sdk INTERFACE cxx_std_17)

install(TARGETS thoon_sdk EXPORT ThoonTargets)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT ThoonTargets
  FILE ThoonTargets.cmake
  NAMESPACE Thoon::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Thoon
)

configure_package_config_file(
  cmake/ThoonConfig.cmake.in
  "${CMAKE_CURRENT_BINARY_DIR}/ThoonConfig.cmake"
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Thoon
)
write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/ThoonConfigVersion.cmake"
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion
  ARCH_INDEPENDENT
)
install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/ThoonConfig.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/ThoonConfigVersion.cmake"
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Thoon
)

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
