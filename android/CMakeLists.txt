cmake_minimum_required(VERSION 3.22)
project(OrreDROID LANGUAGES C CXX ASM)

if(NOT ANDROID OR NOT ANDROID_ABI STREQUAL "arm64-v8a")
    message(FATAL_ERROR "OrreDROID requires the Android arm64-v8a toolchain")
endif()
if(ANDROID_PLATFORM_LEVEL LESS 33)
    message(FATAL_ERROR "OrreDROID's crash diagnostics require Android API 33")
endif()
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/jni")
get_filename_component(ORRE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(EXT "${ORRE_ROOT}/ext")

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
add_subdirectory("${ORRE_SDL_SOURCE}" sdl EXCLUDE_FROM_ALL)
set(SMS_GX_METAL OFF CACHE BOOL "" FORCE)
set(SMS_GX_VULKAN ON CACHE BOOL "" FORCE)
set(SMS_GX_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${EXT}/sms_gx" renderer EXCLUDE_FROM_ALL)
find_path(ORRE_OPENGL_REGISTRY GL/glcorearb.h REQUIRED)
target_include_directories(sms_gx PRIVATE "${ORRE_OPENGL_REGISTRY}")
if(NOT SMS_GX_VULKAN_BUILT)
    message(FATAL_ERROR "OrreDROID requires the renderer's Vulkan dependencies")
endif()
add_subdirectory("${EXT}/gba_link" gba EXCLUDE_FROM_ALL)
file(READ "${EXT}/gba_link/colo_gba.h" gba_header)
string(REGEX MATCHALL "colo_mgba_[a-z_]+" gba_api "${gba_header}")
list(REMOVE_DUPLICATES gba_api)
list(TRANSFORM gba_api PREPEND "--keep-global-symbol=")
add_custom_command(OUTPUT gba_core.o
    COMMAND "${CMAKE_LINKER}" -r --whole-archive $<TARGET_FILE:colo_gba> $<TARGET_FILE:mgba>
        --no-whole-archive -o gba_core.full.o
    COMMAND "${CMAKE_OBJCOPY}" ${gba_api} gba_core.full.o gba_core.o
    DEPENDS colo_gba mgba "${EXT}/gba_link/colo_gba.h" VERBATIM)

set(thp_sources "${EXT}/sms_thp/THPDec.c" "${EXT}/sms_thp/THPAudio.c")
add_library(orre_thp OBJECT ${thp_sources})
target_compile_options(orre_thp PRIVATE -fcommon -fwrapv -fno-strict-aliasing -include "${EXT}/port_headers/port_compat.h")
target_compile_definitions(orre_thp PRIVATE TARGET_PC GEKKO VERSION_GMSE01 NDEBUG=1
    THPInit=sms_THPInit THPVideoDecode=sms_THPVideoDecode THPAudioDecode=sms_THPAudioDecode)
target_include_directories(orre_thp PRIVATE "${EXT}/sms_gx/port_include" "${EXT}/sms_gx/include"
    "${EXT}/port_headers/port_include" "${EXT}/dolphin_sdk/include")
add_custom_command(OUTPUT sms_thp.o
    COMMAND "${CMAKE_LINKER}" -r $<TARGET_OBJECTS:orre_thp> -o sms_thp.full.o
    COMMAND "${CMAKE_OBJCOPY}" --keep-global-symbol=sms_THPInit --keep-global-symbol=sms_THPVideoDecode
        --keep-global-symbol=sms_THPAudioDecode sms_thp.full.o sms_thp.o
    COMMAND_EXPAND_LISTS
    DEPENDS orre_thp $<TARGET_OBJECTS:orre_thp> VERBATIM)

file(GLOB host CONFIGURE_DEPENDS "${ORRE_ROOT}/host/*.c" "${ORRE_ROOT}/host/*.cpp")
list(FILTER host EXCLUDE REGEX "/(fntab|stubs|rels)\\.c$")
execute_process(COMMAND "${Python3_EXECUTABLE}" -c
    "import sys; sys.path.insert(0, sys.argv[1]); from game import COLOSSEUM_ONLY; print(';'.join(COLOSSEUM_ONLY))"
    "${ORRE_ROOT}/tools" OUTPUT_VARIABLE colo_only OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)

function(add_game name object_dir)
    include("${object_dir}/game-objects.cmake")
    set(sources ${host})
    if(name STREQUAL "xd")
        foreach(path IN LISTS colo_only)
            list(REMOVE_ITEM sources "${ORRE_ROOT}/host/${path}")
        endforeach()
        file(GLOB xd_sources CONFIGURE_DEPENDS "${ORRE_ROOT}/host/xd/*.c" "${ORRE_ROOT}/host/xd/*.cpp")
        list(APPEND sources ${xd_sources})
    endif()
    set(target "orre_${name}")
    set_source_files_properties(${ORRE_GAME_OBJECTS} PROPERTIES EXTERNAL_OBJECT TRUE)
    add_library(${target} SHARED ${sources} ${ORRE_GAME_SOURCES} ${ORRE_GAME_OBJECTS}
        "${CMAKE_BINARY_DIR}/sms_thp.o" "${CMAKE_BINARY_DIR}/gba_core.o")
    if(name STREQUAL "xd")
        target_compile_definitions(${target} PRIVATE COLO_XD=1)
    endif()
    target_compile_options(${target} PRIVATE -ffp-contract=off -fno-strict-aliasing
        "-Wa,-I${EXT}/inter" "-Wa,-I${object_dir}")
    target_include_directories(${target} PRIVATE "${ORRE_ROOT}/host" "${EXT}/sms_gx/include"
        "${EXT}/sms_gx/src" "${EXT}/sms_gx/port_include" "${EXT}/port_headers/port_include"
        "${EXT}/dolphin_sdk/include" "${EXT}/port_headers")
    target_link_libraries(${target} PRIVATE sms_gx SDL2::SDL2 android log dl m)
    target_link_options(${target} PRIVATE -Wl,-z,defs
        "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/game.exports"
        "-Wl,-Map=${CMAKE_BINARY_DIR}/${target}.map")
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/game.exports")
    set_property(SOURCE "${ORRE_ROOT}/host/android.c" APPEND PROPERTY OBJECT_DEPENDS "${ORRE_GAME_DATA}")
endfunction()

add_game(colosseum "${ORRE_COLOSSEUM_OBJECTS}")
add_game(xd "${ORRE_XD_OBJECTS}")

# Mesa's Turnip driver, for Adreno (Driver.java): the driver itself is a download (tools/android_apk.py --turnip)
add_subdirectory("${EXT}/adrenotools" adrenotools)
add_library(orre_driver SHARED driver.cpp)
target_link_libraries(orre_driver PRIVATE adrenotools)
target_link_options(orre_driver PRIVATE -Wl,-z,defs -Wl,--exclude-libs,ALL)
add_dependencies(orre_driver main_hook hook_impl)

if(ORRE_NODE_LIBRARY)
    add_library(orre_node SHARED IMPORTED)
    set_target_properties(orre_node PROPERTIES IMPORTED_LOCATION "${ORRE_NODE_LIBRARY}")
    add_library(orre_launcher SHARED launcher.cpp)
    target_link_libraries(orre_launcher PRIVATE orre_node "${CMAKE_SYSROOT}/usr/lib/aarch64-linux-android/libc++_shared.so")
    target_link_options(orre_launcher PRIVATE -Wl,-z,defs)
endif()
