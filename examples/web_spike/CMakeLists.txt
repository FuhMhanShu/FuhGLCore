cmake_minimum_required(VERSION 3.20)
project(FuhGLCoreWebSpike LANGUAGES CXX)

# W0 is deliberately isolated from the native loader/window/SDK. W1/W2
# integrate these platform abstractions once the browser path is proven.
add_executable(web_capability_tests capability_tests.cpp)
target_compile_features(web_capability_tests PRIVATE cxx_std_17)
set_target_properties(web_capability_tests PROPERTIES CXX_EXTENSIONS OFF)
if(NOT EMSCRIPTEN)
    enable_testing()
    add_test(NAME web_capability_tests COMMAND web_capability_tests)
    return()
endif()

add_executable(web_triangle main.cpp)
target_compile_features(web_triangle PRIVATE cxx_std_17)
set_target_properties(web_triangle PROPERTIES CXX_EXTENSIONS OFF SUFFIX ".html")
target_include_directories(web_triangle PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../include")
target_link_options(web_triangle PRIVATE
    "-sMIN_WEBGL_VERSION=2" "-sMAX_WEBGL_VERSION=2"
    "SHELL:--shell-file ${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
# Changing the HTML shell must trigger a relink.
set_property(TARGET web_triangle APPEND PROPERTY LINK_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/shell.html")
