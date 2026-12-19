cmake_minimum_required(VERSION 3.28)
set(EVOGINE_DIR "${CMAKE_CURRENT_LIST_DIR}/evogine" CACHE PATH "Path to the evogine engine")
get_filename_component(EVOGINE_DIR "${EVOGINE_DIR}" ABSOLUTE)
include(${EVOGINE_DIR}/src/cmake/evogine.cmake)
include(${EVOGINE_DIR}/src/cmake/cmake.cmake)
set(APPLICATION_TARGET evogine-editor)
project(evogine-editor LANGUAGES C CXX)

set(PROJECT_ROOT_DIR ${CMAKE_CURRENT_LIST_DIR})
file(GLOB_RECURSE PROJECT_SOURCE_FILES "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
file(GLOB_RECURSE PROJECT_HEADER_FILES "${CMAKE_CURRENT_LIST_DIR}/src/*.h")
add_executable(evogine-editor ${PROJECT_SOURCE_FILES} ${PROJECT_HEADER_FILES})
target_include_directories(evogine-editor PRIVATE "${CMAKE_CURRENT_LIST_DIR}/src/")

set(WINDOW_ENABLED ON CACHE BOOL "Enable feature" FORCE)
set(WINDOW_BACKEND sdl CACHE STRING "Set backend" FORCE)
set(INPUT_ENABLED ON CACHE BOOL "Enable feature" FORCE)
set(INPUT_BACKEND sdl CACHE STRING "Set backend" FORCE)
set(ECS_ENABLED ON CACHE BOOL "Enable feature" FORCE)
set(GRAPHICS_ENABLED ON CACHE BOOL "Enable feature" FORCE)
set(GRAPHICS_BACKEND opengl CACHE STRING "Set backend" FORCE)
set(RESOURCE_ENABLED ON CACHE BOOL "Enable feature" FORCE)
set(NLOHMANNJSON_EXTENSION_ENABLED ON CACHE BOOL "Enable feature" FORCE)
set(STB_EXTENSION_ENABLED ON CACHE BOOL "Enable feature" FORCE)
set(UTILS_ENABLED ON CACHE BOOL "Enable feature" FORCE)
set(IMGUI_EXTENSION_ENABLED OFF CACHE BOOL "Editor builds its own ImGui" FORCE)
set(SDL_EXTENSION_ENABLED ON CACHE BOOL "Enable feature" FORCE)

if (EMSCRIPTEN)
    # The editor relies on C++ exceptions (JSON parsing), so every target is built with them
    add_compile_options(-fwasm-exceptions)
    add_link_options(-fwasm-exceptions)
endif ()

add_subdirectory(${EVOGINE_DIR}/src engine_build)

set(EDITOR_IMGUI_DIR ${EVOGINE_DIR}/thirdparty/imgui)
add_library(editor_imgui STATIC
        ${EDITOR_IMGUI_DIR}/imgui.cpp
        ${EDITOR_IMGUI_DIR}/imgui_draw.cpp
        ${EDITOR_IMGUI_DIR}/imgui_demo.cpp
        ${EDITOR_IMGUI_DIR}/imgui_widgets.cpp
        ${EDITOR_IMGUI_DIR}/imgui_tables.cpp
        ${EDITOR_IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp
        ${EDITOR_IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
        ${EDITOR_IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(editor_imgui PUBLIC ${EDITOR_IMGUI_DIR} ${EDITOR_IMGUI_DIR}/backends)
target_link_libraries(editor_imgui PUBLIC SDL3::SDL3-static)

target_link_libraries(evogine-editor PRIVATE evogine editor_imgui)

file(GLOB_RECURSE EDITOR_ENGINE_TEMPLATE_DIRS LIST_DIRECTORIES true "${EVOGINE_DIR}/src/*")
list(FILTER EDITOR_ENGINE_TEMPLATE_DIRS INCLUDE REGEX "/component_templates$")
if (EMSCRIPTEN)
    # The browser has no access to the host file system: package the template folders into the
    # virtual file system under /evogine/<path inside the engine> and point the editor there.
    set(EDITOR_WEB_TEMPLATE_DIRS "")
    foreach (template_dir IN LISTS EDITOR_ENGINE_TEMPLATE_DIRS)
        file(RELATIVE_PATH relative_dir "${EVOGINE_DIR}" "${template_dir}")
        # The engine's own component registry reads them from game://templates (natively a post-build copy)
        target_link_options(evogine-editor PRIVATE
                "SHELL:--preload-file \"${template_dir}@/evogine/${relative_dir}\""
                "SHELL:--preload-file \"${template_dir}@/game/templates\"")
        list(APPEND EDITOR_WEB_TEMPLATE_DIRS "/evogine/${relative_dir}")
    endforeach ()
    set(EDITOR_ENGINE_TEMPLATE_DIRS ${EDITOR_WEB_TEMPLATE_DIRS})
endif ()
list(JOIN EDITOR_ENGINE_TEMPLATE_DIRS "|" EDITOR_ENGINE_TEMPLATE_DIRS_STRING)
target_compile_definitions(evogine-editor PRIVATE
        EDITOR_ENGINE_TEMPLATE_DIRS="${EDITOR_ENGINE_TEMPLATE_DIRS_STRING}"
)

ADD_RESOURCE_PATH("game,${CMAKE_CURRENT_LIST_DIR}/resources")
GENERATE_RESOURCE_HEADER()
generate_components()
GENERATE_ECS_HEADER()

if (EMSCRIPTEN)
    # Produces index.html/.js/.wasm/.data, ready to be served as a static site (GitHub Pages)
    set(EDITOR_WEB_SHELL "${CMAKE_CURRENT_LIST_DIR}/web/shell.html")
    file(GLOB_RECURSE EDITOR_WEB_EXAMPLE_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/examples/*")
    # The sample game's sources, without its build output and generated files (opened with ?-project=...)
    set(EDITOR_WEB_GAME "${CMAKE_CURRENT_LIST_DIR}/games/lantern-grove")
    set(EDITOR_WEB_GAME_PARTS lantern-grove.evoproject.json component_templates resources/prefabs resources/scenes
            resources/sounds resources/sprites scripts/src)
    set(EDITOR_WEB_GAME_OPTIONS)
    foreach (part IN LISTS EDITOR_WEB_GAME_PARTS)
        list(APPEND EDITOR_WEB_GAME_OPTIONS "SHELL:--preload-file \"${EDITOR_WEB_GAME}/${part}@/games/lantern-grove/${part}\"")
        if (IS_DIRECTORY "${EDITOR_WEB_GAME}/${part}")
            file(GLOB_RECURSE part_files CONFIGURE_DEPENDS "${EDITOR_WEB_GAME}/${part}/*")
            list(APPEND EDITOR_WEB_EXAMPLE_FILES ${part_files})
        else ()
            list(APPEND EDITOR_WEB_EXAMPLE_FILES "${EDITOR_WEB_GAME}/${part}")
        endif ()
    endforeach ()
    set_target_properties(evogine-editor PROPERTIES OUTPUT_NAME "index" SUFFIX ".html"
            LINK_DEPENDS "${EDITOR_WEB_SHELL};${CMAKE_CURRENT_LIST_DIR}/web/local_folder.js;${EDITOR_WEB_EXAMPLE_FILES}")
    # Resource mounts resolve relative to the working directory ("engine", "game")
    target_link_options(evogine-editor PRIVATE
            "SHELL:--shell-file \"${EDITOR_WEB_SHELL}\""
            "SHELL:--pre-js \"${CMAKE_CURRENT_LIST_DIR}/web/local_folder.js\""
            "SHELL:--preload-file \"${EVOGINE_DIR}/resources@/engine\""
            "SHELL:--preload-file \"${CMAKE_CURRENT_LIST_DIR}/examples@/examples\""
            ${EDITOR_WEB_GAME_OPTIONS}
            "-lidbfs.js"
            "-sFORCE_FILESYSTEM=1"
            "-sEXPORTED_RUNTIME_METHODS=FS,IDBFS"
            "-sSTACK_SIZE=1048576"
    )
endif ()
