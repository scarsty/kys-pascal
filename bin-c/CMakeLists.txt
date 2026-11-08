cmake_minimum_required(VERSION 3.16)
option(KYS_BUILD_GUI "Build the SDL game frontend" ON)
if(KYS_BUILD_GUI)
    list(APPEND VCPKG_MANIFEST_FEATURES gui)
endif()
project(kys LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(EMSCRIPTEN AND WASM_DEPS_DIR)
    list(PREPEND CMAKE_PREFIX_PATH "${WASM_DEPS_DIR}")
    list(PREPEND CMAKE_FIND_ROOT_PATH "${WASM_DEPS_DIR}")
    # Use the prebuilt dependency exports, including WebP's static targets.
    set(CMAKE_FIND_PACKAGE_PREFER_CONFIG ON)
    set(SDL3_DIR "${WASM_DEPS_DIR}/share/sdl3")
endif()

# --- mlcc 辅助库 (filefunc / PotConv / strfunc / INIReader 等) ---
if(NOT DEFINED MLCC_DIR)
    if(DEFINED ENV{MLCC_DIR})
        set(MLCC_DIR "$ENV{MLCC_DIR}")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../mlcc/filefunc.cpp")
        set(MLCC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../mlcc")
    elseif(EXISTS "C:/project/mlcc/filefunc.cpp")
        set(MLCC_DIR "C:/project/mlcc")
    else()
        message(FATAL_ERROR "Cannot find mlcc. Set -DMLCC_DIR=<path> or clone https://github.com/scarsty/mlcc")
    endif()
endif()

file(TO_CMAKE_PATH "${MLCC_DIR}" MLCC_DIR)
message(STATUS "Using mlcc from: ${MLCC_DIR}")

# --- 源文件 ---
add_library(kys_backend STATIC
    kys_backend.cpp
    kys_character.cpp
    kys_presentation.cpp
    kys_game.cpp
    kys_party.cpp
    kys_campaign.cpp
    kys_operations.cpp
    kys_exploration.cpp
    kys_effects.cpp
    kys_queries.cpp
    kys_observation.cpp
    kys_save.cpp
    kys_save_slots.cpp
    kys_packed_save.cpp
    kys_text.cpp
    kys_content_io.cpp
    kys_script.cpp
    kys_event.cpp
    kys_battle.cpp
    kys_battle_control.cpp
    kys_rules.cpp
    mods/mod.cpp
    mods/registry.cpp
    mods/base.cpp
    mods/xiaozhu.cpp
    mods/dragon.cpp
    mods/tianshu_qixia.cpp
    mods/boluo_sanguo.cpp
    mods/xiaomeng.cpp
    mods/zaizhan.cpp
    mods/ptt.cpp
    mods/weizheng.cpp
    mods/tianshu_jie.cpp
    mods/shake_world.cpp
    mods/zhenlong.cpp
    mods/wenqing.cpp
    mods/other.cpp
    rules/remake.cpp
    rules/dragon_dos12.cpp
    rules/growth_state.cpp
    "${MLCC_DIR}/filefunc.cpp"
    "${MLCC_DIR}/PotConv.cpp"
    "${MLCC_DIR}/SimpleCC.cpp"
    "${MLCC_DIR}/strfunc.cpp"
)

# --- 依赖库查找 ---
if(EMSCRIPTEN)
    if(NOT EXISTS "${WASM_ICONV_DIR}/lib/libiconv.a")
        message(FATAL_ERROR "GNU libiconv is required for Big5 encoding; build with web/build.ps1")
    endif()
    set(Iconv_IS_BUILT_IN FALSE CACHE BOOL "Use GNU libiconv for Big5 output" FORCE)
    set(Iconv_INCLUDE_DIR "${WASM_ICONV_DIR}/include" CACHE PATH "GNU libiconv headers" FORCE)
    set(Iconv_LIBRARY "${WASM_ICONV_DIR}/lib/libiconv.a" CACHE FILEPATH "GNU libiconv" FORCE)
endif()
find_package(Iconv REQUIRED)

target_include_directories(kys_backend PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${MLCC_DIR}"
)

target_link_libraries(kys_backend PUBLIC
    Iconv::Iconv
)

if(MSVC)
    target_compile_options(kys_backend PUBLIC /utf-8)
endif()

option(KYS_BUILD_MCP "Build the native stdio MCP frontend" ON)
option(KYS_BUILD_UI_DEMO "Build the standalone coroutine UI example" OFF)
if(KYS_BUILD_GUI)
    find_package(asio CONFIG REQUIRED)
    find_package(SDL3 REQUIRED)
    find_package(SDL3_image CONFIG REQUIRED)
    find_package(SDL3_ttf REQUIRED)
    find_package(SDL3_mixer REQUIRED)
    add_library(kys_ui STATIC kys_ui.cpp)
    target_link_libraries(kys_ui PUBLIC asio::asio SDL3::SDL3)
    target_include_directories(kys_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    if(WIN32)
        target_compile_definitions(kys_ui PUBLIC _WIN32_WINNT=0x0601)
    endif()
    if(EMSCRIPTEN)
        # The browser build has one SDL/Asio thread and yields through Asyncify.
        target_compile_definitions(kys_ui PUBLIC ASIO_DISABLE_THREADS)
    endif()
    add_library(kys_gui STATIC
        kys_frontend.cpp kys_gui_context.cpp kys_gui_resources.cpp kys_script_gui.cpp
        kys_engine.cpp kys_draw.cpp kys_main.cpp kys_battle_gui.cpp
        kys_gui_settings.cpp kys_gui_exploration.cpp kys_gui_path.cpp
        kys_gui_menu.cpp kys_gui_status.cpp kys_gui_save_dialog.cpp kys_gui_travel.cpp
        kys_presenter.cpp kys_sprite.cpp kys_audio.cpp kys_assets.cpp kys_engine_draw.cpp kys_engine_text.cpp kys_gui_utils.cpp)
    target_link_libraries(kys_gui PUBLIC kys_backend kys_ui SDL3::SDL3 SDL3_image::SDL3_image SDL3_ttf::SDL3_ttf SDL3_mixer::SDL3_mixer)
    add_executable(kys main.cpp)
    target_link_libraries(kys PRIVATE kys_gui)
    if(KYS_BUILD_UI_DEMO AND NOT EMSCRIPTEN)
        add_executable(kys_ui_demo examples/ui_flow.cpp)
        target_link_libraries(kys_ui_demo PRIVATE kys_gui)
    endif()
    if(EMSCRIPTEN)
        target_sources(kys PRIVATE kys_web.cpp)
        target_link_libraries(kys_gui PUBLIC bz2 brotlidec brotlicommon)
        target_link_directories(kys PRIVATE "${WASM_DEPS_DIR}/lib")
        target_compile_options(kys_backend PRIVATE -O3 -fexceptions)
        target_compile_options(kys_gui PRIVATE -O3 -fexceptions)
        target_compile_options(kys_ui PRIVATE -O3 -fexceptions)
        target_link_options(kys PRIVATE
            -O3 -sASYNCIFY -sASYNCIFY_STACK_SIZE=262144 -sSTACK_SIZE=1048576
            -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=134217728
            -sFORCE_FILESYSTEM=1 -lidbfs.js -sASYNCIFY_IMPORTS=__syscall_openat
            -sNO_DISABLE_EXCEPTION_CATCHING -sASSERTIONS=1
            "-sEXPORTED_RUNTIME_METHODS=['FS','IDBFS','ccall','UTF8ToString','stringToUTF8']"
            --pre-js "${CMAKE_CURRENT_SOURCE_DIR}/../web/runtime.js")
        set_target_properties(kys PROPERTIES OUTPUT_NAME kys-dragon SUFFIX .js
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../web/dist"
            LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../web/runtime.js")
    endif()
endif()
if(KYS_BUILD_MCP)
    find_package(glaze CONFIG REQUIRED)
    add_executable(kys_mcp kys_mcp.cpp)
    target_link_libraries(kys_mcp PRIVATE kys_backend glaze::glaze)
    if(MSVC)
        target_compile_options(kys_mcp PRIVATE /utf-8)
    endif()
endif()

include(CTest)
if(BUILD_TESTING AND KYS_BUILD_GUI AND NOT EMSCRIPTEN)
    add_executable(kys_ui_tests tests/ui_tests.cpp)
    target_link_libraries(kys_ui_tests PRIVATE kys_ui)
    add_test(NAME ui_coroutines COMMAND kys_ui_tests)
    set_tests_properties(ui_coroutines PROPERTIES TIMEOUT 20)
    add_executable(kys_rendering_tests tests/rendering_tests.cpp)
    target_link_libraries(kys_rendering_tests PRIVATE kys_gui)
    add_test(NAME rendering_regressions COMMAND kys_rendering_tests)
endif()
