cmake_minimum_required(VERSION 3.24)
project(FluxSAI VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# 1. SDL2 (static)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    SDL2
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG        release-2.30.10
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(SDL2)

# 2. FreeType (static)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
FetchContent_Declare(
    freetype
    GIT_REPOSITORY https://github.com/freetype/freetype.git
    GIT_TAG        VER-2-13-3
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(freetype)

# Ensure FindFreetype shim resolves to FetchContent freetype
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# 3. nlohmann/json
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.11.3
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# 4. RmlUi 6.0 (static, backend compiled directly)
set(RMLUI_SAMPLES OFF CACHE BOOL "" FORCE)
set(RMLUI_TESTS OFF CACHE BOOL "" FORCE)
set(RMLUI_SVG_PLUGIN OFF CACHE BOOL "" FORCE)
set(RMLUI_LOTTIE_PLUGIN OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    RmlUi
    GIT_REPOSITORY https://github.com/mikke89/RmlUi.git
    GIT_TAG        6.0
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(RmlUi)

# 5. MySQL 8.0 C API
set(MYSQL_ROOT "C:/Program Files/MySQL/MySQL Server 8.0" CACHE PATH "Path to MySQL Server 8.0")
if(NOT EXISTS "${MYSQL_ROOT}/include/mysql.h")
    message(FATAL_ERROR "MySQL header not found at ${MYSQL_ROOT}/include/mysql.h. Set -DMYSQL_ROOT=...")
endif()

set(FLUXSAI_SOURCES
    src/main.cpp
    src/core/I18n.cpp
    src/core/ScriptTemplates.cpp
    src/core/SmartMetadata.cpp
    src/core/SqlGenerator.cpp
    src/core/SqlParser.cpp
    src/core/Storage.cpp
    src/db/MySqlClient.cpp
    src/platform/WinPlatform.cpp
    src/ui/BackgroundRenderer.cpp
    src/ui/AppWindow.cpp
    src/ui/EditorController.cpp
    assets/fluxsai.rc
)

set(RMLUI_BACKEND_SOURCES
    "${rmlui_SOURCE_DIR}/Backends/RmlUi_Platform_SDL.cpp"
    "${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp"
)

add_executable(FluxSAI ${FLUXSAI_SOURCES} ${RMLUI_BACKEND_SOURCES})

target_include_directories(FluxSAI PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${rmlui_SOURCE_DIR}/Include"
    "${rmlui_SOURCE_DIR}/Backends"
    "${MYSQL_ROOT}/include"
)

target_compile_definitions(FluxSAI PRIVATE
    SDL_MAIN_HANDLED
    RMLUI_STATIC_LIB
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)

if(MSVC)
    target_compile_options(FluxSAI PRIVATE /utf-8 /W3)
    target_link_options(FluxSAI PRIVATE
        $<$<CONFIG:Release>:/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup>
        $<$<CONFIG:RelWithDebInfo>:/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup>
    )
endif()

target_link_libraries(FluxSAI PRIVATE
    RmlUi::RmlUi
    SDL2::SDL2-static
    freetype
    nlohmann_json::nlohmann_json
    "${MYSQL_ROOT}/lib/libmysql.lib"
    opengl32
    comdlg32
    shell32
    ws2_32
    user32
    gdi32
    imm32
    version
    winmm
    setupapi
    ole32
    oleaut32
    advapi32
)

# Post-build: copy MySQL runtime DLLs and UI directory next to executable
if(EXISTS "${MYSQL_ROOT}/lib/libmysql.dll")
    add_custom_command(TARGET FluxSAI POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MYSQL_ROOT}/lib/libmysql.dll"
            "$<TARGET_FILE_DIR:FluxSAI>/libmysql.dll"
    )
endif()
foreach(_ssl_dll "libssl-3-x64.dll" "libcrypto-3-x64.dll")
    if(EXISTS "${MYSQL_ROOT}/bin/${_ssl_dll}")
        add_custom_command(TARGET FluxSAI POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${MYSQL_ROOT}/bin/${_ssl_dll}"
                "$<TARGET_FILE_DIR:FluxSAI>/${_ssl_dll}"
        )
    elseif(EXISTS "${MYSQL_ROOT}/lib/${_ssl_dll}")
        add_custom_command(TARGET FluxSAI POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${MYSQL_ROOT}/lib/${_ssl_dll}"
                "$<TARGET_FILE_DIR:FluxSAI>/${_ssl_dll}"
        )
    endif()
endforeach()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ui")
    add_custom_command(TARGET FluxSAI POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/ui"
            "$<TARGET_FILE_DIR:FluxSAI>/ui"
    )
endif()
