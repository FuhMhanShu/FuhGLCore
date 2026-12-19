# W3: helpers of the FuhGLCore web SDK (Emscripten / WebGL 2).
#
#   fuhgl_add_web_executable(<target> <sources>...
#       [SHELL_FILE <html>]     page template (default: the SDK's minimal canvas page)
#       [TITLE <text>])         <title> / heading of the default page
#
# Builds <target>.html/.js/.wasm, links FuhGLCore::web_platform and keeps the target out of
# GNU extensions. Pass further link options (e.g. -sALLOW_MEMORY_GROWTH=1) as usual with
# target_link_options().
include_guard(GLOBAL)

set(FUHGL_WEB_DEFAULT_SHELL "${CMAKE_CURRENT_LIST_DIR}/web/shell.html" CACHE INTERNAL
    "default page template of fuhgl_add_web_executable()")

function(fuhgl_add_web_executable target)
    cmake_parse_arguments(PARSE_ARGV 1 FUHGL "" "SHELL_FILE;TITLE" "")
    if(NOT EMSCRIPTEN)
        message(FATAL_ERROR "fuhgl_add_web_executable(${target}): needs an Emscripten toolchain (emcmake cmake ...)")
    endif()
    if(NOT FUHGL_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "fuhgl_add_web_executable(${target}): no sources")
    endif()
    add_executable(${target} ${FUHGL_UNPARSED_ARGUMENTS})
    target_link_libraries(${target} PRIVATE FuhGLCore::web_platform)
    set_target_properties(${target} PROPERTIES SUFFIX ".html" CXX_EXTENSIONS OFF)
    set(shell "${FUHGL_SHELL_FILE}")
    if(NOT shell)
        set(title "${FUHGL_TITLE}")
        if(NOT title)
            set(title "${target}")
        endif()
        set(FUHGL_WEB_TITLE "${title}")
        set(shell "${CMAKE_CURRENT_BINARY_DIR}/${target}_shell.html")
        configure_file("${FUHGL_WEB_DEFAULT_SHELL}" "${shell}" @ONLY)
    elseif(NOT IS_ABSOLUTE "${shell}")
        set(shell "${CMAKE_CURRENT_SOURCE_DIR}/${shell}")
    endif()
    target_link_options(${target} PRIVATE "SHELL:--shell-file ${shell}")
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${shell}")
endfunction()
