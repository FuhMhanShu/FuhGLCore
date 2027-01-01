cmake_minimum_required(VERSION 3.20)
project(FuhGLCore VERSION 0.1.0 LANGUAGES CXX)

option(FUHGL_BUILD_EXAMPLES "Build FuhGLCore examples" ON)
option(FUHGL_BUILD_TESTS "Build FuhGLCore tests" ON)

if(EMSCRIPTEN)
    # W1: experimental platform slice. W2a adds the GL loader and the GL wrapper
    # module (WebGL 2 through Emscripten), W2b the render module.
    add_library(fuhglwebplatform STATIC
        src/platform/window_web.cpp src/platform/web_frame_loop.cpp src/platform/web_input.cpp
        src/platform/web_host.cpp src/platform/app_web.cpp
        src/gl/loader.cpp src/gl/error.cpp src/gl/info.cpp src/gl/shader.cpp src/gl/glsl_variants.cpp
        src/gl/program.cpp src/gl/buffer.cpp src/gl/vao.cpp src/gl/texture.cpp src/gl/renderbuffer.cpp
        src/gl/framebuffer.cpp src/gl/state.cpp src/gl/sampler.cpp src/gl/sync.cpp
        # W2b: render module (forward/deferred renderers, lights, shadows, post chain, meshes, text)
        src/skybox.cpp
        src/render/mesh.cpp src/render/culling.cpp src/render/material.cpp src/render/environment.cpp
        src/render/graph.cpp src/render/light.cpp src/render/shadow.cpp src/render/shadow_kit.cpp
        src/render/forward_renderer.cpp src/render/deferred_renderer.cpp src/render/forward.cpp
        src/render/deferred.cpp src/render/procedural.cpp src/render/terrain.cpp src/render/lod.cpp
        src/render/simplify.cpp src/render/post_chain.cpp src/render/solid.cpp src/render/sculpt.cpp src/render/text.cpp
        src/render/wireframe.cpp)
    add_library(FuhGLCore::web_platform ALIAS fuhglwebplatform)
    include(GNUInstallDirs)
    target_include_directories(fuhglwebplatform PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
    target_compile_features(fuhglwebplatform PUBLIC cxx_std_17)
    target_link_options(fuhglwebplatform INTERFACE "-sMIN_WEBGL_VERSION=2" "-sMAX_WEBGL_VERSION=2")
    set_target_properties(fuhglwebplatform PROPERTIES EXPORT_NAME web_platform)

    # W3: downstream projects link FuhGLCore::fuhglcore on every target; in the web SDK that name
    # is the browser subset (platform + GL + render modules), see docs/en/tutorials/web-w3-sdk.md
    add_library(fuhglcore INTERFACE)
    target_link_libraries(fuhglcore INTERFACE fuhglwebplatform)
    add_library(FuhGLCore::fuhglcore ALIAS fuhglcore)

    # W3: fuhgl_add_web_executable() + default shell page, usable from the build tree
    # (add_subdirectory/FetchContent) and from the installed package (find_package)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/FuhGLCoreWeb.cmake")

    # --- install / package export (web SDK) ---
    set(FUHGL_PACKAGE_WEB ON)
    install(TARGETS fuhglwebplatform fuhglcore
        EXPORT FuhGLCoreTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    include(CMakePackageConfigHelpers)
    install(EXPORT FuhGLCoreTargets NAMESPACE FuhGLCore:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/FuhGLCore)
    # wasm32 (CMAKE_SIZEOF_VOID_P 4): the version file also keeps native consumers away
    write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/FuhGLCoreConfigVersion.cmake
        VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
    configure_package_config_file(cmake/FuhGLCoreConfig.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/FuhGLCoreConfig.cmake
        INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/FuhGLCore)
    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/FuhGLCoreConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/FuhGLCoreConfigVersion.cmake
        cmake/FuhGLCoreWeb.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/FuhGLCore)
    install(FILES cmake/web/shell.html DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/FuhGLCore/web)
    if(FUHGL_BUILD_EXAMPLES)
        add_subdirectory(examples/web_window)
        add_subdirectory(examples/web_input)
        add_subdirectory(examples/web_host)
        add_subdirectory(examples/web_app)
        add_subdirectory(examples/web_gl)
        add_subdirectory(examples/web_forward)
        add_subdirectory(examples/web_deferred)
        add_subdirectory(examples/web_effects)
    endif()
    return()
endif()

if(APPLE)
    enable_language(OBJCXX)
endif()

add_library(fuhglcore STATIC
    src/gl/loader.cpp
    src/gl/error.cpp
    src/gl/info.cpp
    src/gl/shader.cpp
    src/gl/glsl_variants.cpp
    src/gl/program.cpp
    src/gl/buffer.cpp
    src/gl/vao.cpp
    src/gl/texture.cpp
    src/gl/renderbuffer.cpp
    src/gl/framebuffer.cpp
    src/gl/state.cpp
    src/gl/sampler.cpp
    src/gl/sync.cpp
    src/gl/program_pipeline.cpp
    src/gl/transform_feedback.cpp
    src/gl/ext/bindless.cpp
    src/skybox.cpp
    src/app.cpp
    src/render/mesh.cpp
    src/render/culling.cpp
    src/render/material.cpp
    src/render/environment.cpp
    src/render/graph.cpp
    src/render/light.cpp
    src/render/shadow.cpp
    src/render/shadow_kit.cpp
    src/render/forward_renderer.cpp
    src/render/deferred_renderer.cpp
    src/render/forward.cpp
    src/render/deferred.cpp
    src/render/procedural.cpp
    src/render/terrain.cpp
    src/render/lod.cpp
    src/render/simplify.cpp
    src/render/post_chain.cpp
    src/render/solid.cpp
    src/render/sculpt.cpp
    src/render/text.cpp
    src/render/wireframe.cpp
    src/platform/gamepad.cpp
)
add_library(FuhGLCore::fuhglcore ALIAS fuhglcore)

target_include_directories(fuhglcore PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_features(fuhglcore PUBLIC cxx_std_17)
set_target_properties(fuhglcore PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    POSITION_INDEPENDENT_CODE ON
)

if(WIN32)
    target_sources(fuhglcore PRIVATE src/platform/window_win32.cpp)
    target_link_libraries(fuhglcore PUBLIC user32 gdi32 opengl32 shell32)
elseif(APPLE)
    target_sources(fuhglcore PRIVATE src/platform/window_cocoa.mm src/platform/gamepad_apple.mm)
    target_link_libraries(fuhglcore PUBLIC "-framework Cocoa" "-framework ApplicationServices" "-framework OpenGL" "-framework GameController")
    set_source_files_properties(src/platform/window_cocoa.mm src/platform/gamepad_apple.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
elseif(UNIX)
    # Linux window backend: X11 (default) or EGL (Wayland window / surfaceless headless)
    set(FUHGL_LINUX_BACKEND "X11" CACHE STRING "Linux window backend: X11 or EGL")
    if(FUHGL_LINUX_BACKEND STREQUAL "EGL")
        target_sources(fuhglcore PRIVATE src/platform/window_egl.cpp)
    else()
        target_sources(fuhglcore PRIVATE src/platform/window_x11.cpp)
    endif()
    target_link_libraries(fuhglcore PUBLIC ${CMAKE_DL_LIBS})
else()
    target_sources(fuhglcore PRIVATE src/platform/window_unsupported.cpp)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(fuhglcore PRIVATE -Wall -Wextra -Wpedantic)
endif()

# --- hardening flags (GNU/Clang, Linux; opt out with -DFUHGL_ENABLE_HARDENING=OFF) ---
option(FUHGL_ENABLE_HARDENING "Compiler/linker hardening (stack protector, FORTIFY, RELRO) for GNU/Clang" ON)
if(FUHGL_ENABLE_HARDENING AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag("-fstack-protector-strong" FUHGL_HAS_STACK_PROTECTOR)
    if(FUHGL_HAS_STACK_PROTECTOR)
        target_compile_options(fuhglcore PRIVATE -fstack-protector-strong)
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        include(CheckLinkerFlag)
        check_cxx_compiler_flag("-fstack-clash-protection" FUHGL_HAS_STACK_CLASH)
        if(FUHGL_HAS_STACK_CLASH)
            target_compile_options(fuhglcore PRIVATE -fstack-clash-protection)
        endif()
        # _FORTIFY_SOURCE only does something with optimization enabled
        target_compile_options(fuhglcore PRIVATE
            $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:-D_FORTIFY_SOURCE=2>)
        check_linker_flag(CXX "-Wl,-z,relro,-z,now" FUHGL_HAS_FULL_RELRO)
        if(FUHGL_HAS_FULL_RELRO)
            target_link_options(fuhglcore PUBLIC -Wl,-z,relro,-z,now)
        endif()
        check_linker_flag(CXX "-Wl,-z,noexecstack" FUHGL_HAS_NOEXECSTACK)
        if(FUHGL_HAS_NOEXECSTACK)
            target_link_options(fuhglcore PUBLIC -Wl,-z,noexecstack)
        endif()
    endif()
endif()

# --- install / package export -------------------------------------------------
include(GNUInstallDirs)
set(FUHGL_PACKAGE_WEB OFF)
install(TARGETS fuhglcore
    EXPORT FuhGLCoreTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

include(CMakePackageConfigHelpers)
install(EXPORT FuhGLCoreTargets
    NAMESPACE FuhGLCore::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/FuhGLCore
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/FuhGLCoreConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
configure_package_config_file(
    cmake/FuhGLCoreConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/FuhGLCoreConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/FuhGLCore
)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/FuhGLCoreConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/FuhGLCoreConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/FuhGLCore
)

# --- examples / tests ---------------------------------------------------------
if(FUHGL_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
if(FUHGL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()



