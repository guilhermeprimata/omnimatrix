cmake_minimum_required(VERSION 3.20)
project(omnimatrix C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(OMX_BUILD_TESTS "Build unit tests" ON)
option(OMX_BUILD_TOOLS "Build offline verification & acoustic calibration tool" ON)
option(OMX_ENABLE_SANITIZERS "Enable ASan + UBSan (Linux GCC/Clang)" OFF)
option(OMX_BUILD_WEB "Build Emscripten WebAssembly module" OFF)

if (CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Werror)
    if (OMX_ENABLE_SANITIZERS)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

set(OMX_CORE_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/core/omx_rom_data.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/omx_vis_rom.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/omx_vis.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/omx_voice.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/omx_gen.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/omx_chop.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/omx_fx.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/omx_storage.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/omx_gfx.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/omx_ui.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/core/omx_engine.c"
)

add_library(omx_core STATIC ${OMX_CORE_SOURCES})
target_include_directories(omx_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/core/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/hal"
)
if (UNIX AND NOT EMSCRIPTEN)
    target_link_libraries(omx_core PUBLIC m)
endif()

if (NOT EMSCRIPTEN AND NOT OMX_BUILD_WEB)
    add_library(omx_hal_test STATIC
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/test/omx_hal_test.c"
    )
    target_include_directories(omx_hal_test PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/hal"
        "${CMAKE_CURRENT_SOURCE_DIR}/core/include"
    )

    if (OMX_BUILD_TESTS)
        enable_testing()
        function(omx_add_test name src)
            add_executable(${name} "${CMAKE_CURRENT_SOURCE_DIR}/${src}")
            target_link_libraries(${name} PRIVATE omx_core omx_hal_test)
            if (UNIX AND NOT APPLE)
                target_link_libraries(${name} PRIVATE m)
            endif()
            add_test(NAME ${name} COMMAND ${name})
        endfunction()

        omx_add_test(test_omx_dsp_synth  tests/unit/test_omx_dsp_synth.c)
        omx_add_test(test_omx_seq_stack  tests/unit/test_omx_seq_stack.c)
        omx_add_test(test_omx_perf_audio tests/unit/test_omx_perf_audio.c)
    endif()

    if (OMX_BUILD_TOOLS)
        add_executable(omx_verify "${CMAKE_CURRENT_SOURCE_DIR}/tools/omx_verify.c")
        target_link_libraries(omx_verify PRIVATE omx_core omx_hal_test)
        if (UNIX AND NOT APPLE)
            target_link_libraries(omx_verify PRIVATE m)
        endif()
        set_target_properties(omx_verify PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tools")
    endif()
endif()

if (EMSCRIPTEN OR OMX_BUILD_WEB)
    add_executable(omnimatrix_web "${CMAKE_CURRENT_SOURCE_DIR}/platform/web/main_web.c")
    target_include_directories(omnimatrix_web PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/hal")
    target_link_libraries(omnimatrix_web PRIVATE omx_core)
    set_target_properties(omnimatrix_web PROPERTIES OUTPUT_NAME "omnimatrix" SUFFIX ".js")
    target_link_options(omnimatrix_web PRIVATE
        "-sMODULARIZE=1"
        "-sEXPORT_NAME=OmniMatrixModule"
        "-sALLOW_MEMORY_GROWTH=1"
        "-sEXPORTED_FUNCTIONS=['_malloc','_free','_omx_web_init','_omx_web_process','_omx_web_service','_omx_web_render','_omx_web_fb_rgba','_omx_web_button','_omx_web_key','_omx_web_encoder','_omx_web_btn_led','_omx_web_key_led']"
        "-sEXPORTED_RUNTIME_METHODS=['HEAPF32','HEAPU8']"
    )
endif()
