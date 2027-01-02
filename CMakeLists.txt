cmake_minimum_required(VERSION 3.25)
project(SwitchGamesRecomp C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The game this build is for: games/<NX_GAME>/ holds what only that game needs (game.cpp: nx/game.h), the shared
# runtime is the rest. One build directory per game.
set(NX_GAME "p5r" CACHE STRING "Game to build (a folder under games/)")
set(NX_GAME_DIR "${CMAKE_SOURCE_DIR}/games/${NX_GAME}")
if(NOT EXISTS "${NX_GAME_DIR}/game.cpp")
    message(FATAL_ERROR "games/${NX_GAME}/game.cpp not found")
endif()

# Generated code of the game (python -m recomp <nso> <gen dir>/<module> --name <module> --base ...). Never committed.
# Hades keeps the layout from before there were other games (private/gen); the others use private/<game>/gen.
if(NX_GAME STREQUAL "hades")
    set(NX_GEN_DEFAULT "${CMAKE_SOURCE_DIR}/private/gen")
else()
    set(NX_GEN_DEFAULT "${CMAKE_SOURCE_DIR}/private/${NX_GAME}/gen")
endif()
set(NX_GEN_DIR "${NX_GEN_DEFAULT}" CACHE PATH "Recompiled module sources")

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    add_compile_options(-Wno-unused-label -Wno-unused-value -Wno-parentheses-equality -Wno-unused-variable
                        -Wno-unused-but-set-variable -Wno-constant-logical-operand -Wno-unused-function)
endif()
if(MSVC)
    add_compile_options(/arch:AVX2)
endif()
if(WIN32)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# Unit tests of runtime pieces that build without the game (docs/nvn/WINDOWS-PLAN.md, "Test plan"): ctest.
option(NX_TESTS "Build the standalone unit tests" OFF)
# The public build: no log file and no file-triggered diagnostics (runtime/src/platform.h kDiagnostics).
option(NX_RELEASE "Public build: no nx.log file, no file-triggered diagnostics" OFF)
# The build for others: none of the recordings of the game's code, texts and memory (guest_profile.cpp, games/nier/live.cpp),
# which must not travel in logs that players post. Unlike NX_RELEASE it keeps nx.log, and the picture is made in the same way.
option(NX_PUBLIC "Build for others: no recordings of the game's code or memory" OFF)
option(NX_DIAGNOSTICS "Unified low-overhead diagnostics (video, buffers, render lock, audio) for Test Shoo" OFF)
if(NX_TESTS AND NOT ANDROID)
    enable_testing()
    add_executable(gpu_pick_test tests/gpu_pick_test.cpp runtime/src/nvn/nvn_gpu_pick.cpp)
    target_compile_definitions(gpu_pick_test PRIVATE NX_GPU_PICK_STANDALONE)
    target_include_directories(gpu_pick_test PRIVATE runtime/src/nvn)
    add_test(NAME gpu_pick COMMAND gpu_pick_test)
    add_executable(tiling_test tests/tiling_test.cpp runtime/src/nvn/nvn_tiling.cpp)
    target_include_directories(tiling_test PRIVATE runtime/src/nvn)
    add_test(NAME tiling COMMAND tiling_test --selftest)
    add_executable(astc_test tests/astc_test.cpp runtime/src/nvn/nvn_astc.cpp)
    target_include_directories(astc_test PRIVATE runtime/src/nvn)
    add_test(NAME astc COMMAND astc_test --selftest)
    add_executable(shader_cache_test tests/shader_cache_test.cpp runtime/src/nvn/nvn_shaders.cpp
                   runtime/src/nvn/nvn_spirv_reflect.cpp)
    target_compile_definitions(shader_cache_test PRIVATE NX_SHADERS_STANDALONE)
    target_include_directories(shader_cache_test PRIVATE runtime/src/nvn)
    if(EXISTS "${CMAKE_SOURCE_DIR}/private/wonder/spirv")  # the game's own shaders: never in the repository
        add_test(NAME shader_cache COMMAND shader_cache_test "${CMAKE_SOURCE_DIR}/private/wonder")
    endif()
    add_executable(pass_trim_test tests/pass_trim_test.cpp runtime/src/nvn/nvn_pass_trim.cpp)
    target_include_directories(pass_trim_test PRIVATE runtime/src)
    add_test(NAME pass_trim COMMAND pass_trim_test)
    add_executable(spirv_lookup_test tests/spirv_lookup_test.cpp runtime/src/nvn/nvn_spirv_lookup.cpp)
    target_include_directories(spirv_lookup_test PRIVATE runtime/src/nvn)
    add_test(NAME spirv_lookup COMMAND spirv_lookup_test)
    add_executable(state_table_test tests/state_table_test.cpp)
    target_include_directories(state_table_test PRIVATE runtime/src)
    add_test(NAME state_table COMMAND state_table_test)
    add_executable(guest_code_test tests/guest_code_test.cpp)
    target_include_directories(guest_code_test PRIVATE runtime/src)
    add_test(NAME guest_code COMMAND guest_code_test)
    add_executable(still_light_test tests/still_light_test.cpp)
    target_include_directories(still_light_test PRIVATE games/nier)
    add_test(NAME still_light COMMAND still_light_test)
    add_executable(lean_results_test tests/lean_results_test.cpp)
    target_include_directories(lean_results_test PRIVATE runtime/src)
    add_test(NAME lean_results COMMAND lean_results_test)
    add_executable(skip_bounds_test tests/skip_bounds_test.cpp)
    target_include_directories(skip_bounds_test PRIVATE runtime/src)
    add_test(NAME skip_bounds COMMAND skip_bounds_test)
    add_executable(scene_test tests/scene_test.cpp)
    target_include_directories(scene_test PRIVATE runtime/src games/nier)
    add_test(NAME scene COMMAND scene_test)
    add_executable(credits_test tests/credits_test.cpp games/nier/credits_code.cpp)
    target_include_directories(credits_test PRIVATE games/nier)
    add_test(NAME credits COMMAND credits_test)
    add_executable(dpad_test tests/dpad_test.cpp games/nier/dpad_code.cpp)
    target_include_directories(dpad_test PRIVATE games/nier runtime/src)
    add_test(NAME dpad COMMAND dpad_test)
    add_executable(pair_scan_test tests/pair_scan_test.cpp games/nier/pair_scan.cpp)
    target_include_directories(pair_scan_test PRIVATE games/nier)
    add_test(NAME pair_scan COMMAND pair_scan_test)
    add_executable(achievement_save_test tests/achievement_save_test.cpp games/nier/achievement_save.cpp games/nier/gear.cpp games/nier/live_scan.cpp)
    target_include_directories(achievement_save_test PRIVATE games/nier runtime/src)
    add_test(NAME achievement_save COMMAND achievement_save_test)
    add_executable(misc_picture_test tests/misc_picture_test.cpp games/nier/misc_picture.cpp games/nier/logo.cpp games/nier/logo_file.cpp
        games/nier/import/nier_shaders.cpp runtime/src/nvn/nvn_astc.cpp runtime/src/nvn/nvn_tiling.cpp)
    target_include_directories(misc_picture_test PRIVATE games/nier runtime/src)
    add_test(NAME misc_picture COMMAND misc_picture_test)
    add_executable(edge_swipe_test tests/edge_swipe_test.cpp)
    target_include_directories(edge_swipe_test PRIVATE runtime/src)
    add_test(NAME edge_swipe COMMAND edge_swipe_test)
    add_executable(menu_pad_test tests/menu_pad_test.cpp)
    target_include_directories(menu_pad_test PRIVATE runtime/src runtime/include)
    add_test(NAME menu_pad COMMAND menu_pad_test)
    add_executable(setting_history_test tests/setting_history_test.cpp)
    target_include_directories(setting_history_test PRIVATE runtime/src)
    add_test(NAME setting_history COMMAND setting_history_test)
    add_executable(live_settings_test tests/live_settings_test.cpp runtime/src/nvn/nvn_live_settings.cpp)
    target_include_directories(live_settings_test PRIVATE runtime/src)
    add_test(NAME live_settings COMMAND live_settings_test)
    add_executable(bloom_test tests/bloom_test.cpp)
    target_include_directories(bloom_test PRIVATE runtime/src)
    add_test(NAME bloom COMMAND bloom_test)
    find_package(Threads REQUIRED)
    add_executable(memory_wake_test tests/memory_wake_test.cpp runtime/src/memory_wake.cpp)
    target_include_directories(memory_wake_test PRIVATE runtime/include runtime/src)
    target_link_libraries(memory_wake_test PRIVATE Threads::Threads)
    add_test(NAME memory_wake COMMAND memory_wake_test)
    add_executable(address_map_test tests/address_map_test.cpp)
    target_include_directories(address_map_test PRIVATE runtime/src/nvn)
    add_test(NAME address_map COMMAND address_map_test)
    find_package(Threads REQUIRED)
    add_executable(copy_threads_test tests/copy_threads_test.cpp runtime/src/nvn/nvn_copy_threads.cpp)
    target_include_directories(copy_threads_test PRIVATE runtime/include runtime/src runtime/src/nvn)
    target_link_libraries(copy_threads_test PRIVATE Threads::Threads)
    add_executable(page_filter_test tests/page_filter_test.cpp)
    target_include_directories(page_filter_test PRIVATE runtime/src/nvn)
    add_test(NAME page_filter COMMAND page_filter_test)
    add_executable(parking_test tests/parking_test.cpp)
    target_include_directories(parking_test PRIVATE runtime/src)
    target_link_libraries(parking_test PRIVATE Threads::Threads)
    add_test(NAME parking COMMAND parking_test)
    add_test(NAME copy_threads COMMAND copy_threads_test)
    set_tests_properties(copy_threads PROPERTIES ENVIRONMENT NX_COPY_THREADS=2)
    find_path(NX_TEST_VULKAN vulkan/vulkan.h HINTS "$ENV{VULKAN_SDK}/Include" "$ENV{VULKAN_SDK}/include")
    if(NX_TEST_VULKAN)
        add_executable(dedup_test tests/dedup_test.cpp runtime/src/nvn/nvn_dedup.cpp runtime/src/nvn/nvn_copy_threads.cpp
                       runtime/src/nvn/nvn_kept_uploads.cpp runtime/src/nvn/nvn_index_ahead.cpp)
        target_include_directories(dedup_test PRIVATE runtime/include runtime/src runtime/src/nvn "${NX_TEST_VULKAN}")
        target_link_libraries(dedup_test PRIVATE Threads::Threads)
        add_test(NAME dedup COMMAND dedup_test)
        set_tests_properties(dedup PROPERTIES ENVIRONMENT NX_COPY_THREADS=2)
        add_executable(change_tags_test tests/change_tags_test.cpp runtime/src/nvn/nvn_incarnation.cpp)
        target_include_directories(change_tags_test PRIVATE runtime/include runtime/src runtime/src/nvn "${NX_TEST_VULKAN}")
        target_link_libraries(change_tags_test PRIVATE Threads::Threads)
        add_test(NAME change_tags COMMAND change_tags_test)
        add_executable(skip_hidden_test tests/skip_hidden_test.cpp runtime/src/nvn/nvn_skip_hidden.cpp)
        target_include_directories(skip_hidden_test PRIVATE runtime/include runtime/src runtime/src/nvn "${NX_TEST_VULKAN}")
        add_test(NAME skip_hidden COMMAND skip_hidden_test)
        add_executable(even_pacing_test tests/even_pacing_test.cpp runtime/src/nvn/nvn_even_pacing.cpp)
        target_include_directories(even_pacing_test PRIVATE runtime/include runtime/src/nvn)
        add_test(NAME even_pacing COMMAND even_pacing_test)
        add_executable(log_rotate_test tests/log_rotate_test.cpp)
        target_include_directories(log_rotate_test PRIVATE runtime/src)
        add_test(NAME log_rotate COMMAND log_rotate_test)
        add_executable(hold_rate_test tests/hold_rate_test.cpp)
        target_include_directories(hold_rate_test PRIVATE runtime/src/nvn)
        add_test(NAME hold_rate COMMAND hold_rate_test)
        add_executable(framegen_budget_test tests/framegen_budget_test.cpp)
        target_include_directories(framegen_budget_test PRIVATE runtime/src/nvn)
        add_test(NAME framegen_budget COMMAND framegen_budget_test)
        add_executable(late_present_test tests/late_present_test.cpp)
        target_include_directories(late_present_test PRIVATE runtime/src/nvn)
        target_link_libraries(late_present_test PRIVATE Threads::Threads)
        add_test(NAME late_present COMMAND late_present_test)
        find_library(NX_TEST_VULKAN_LIB NAMES vulkan libvulkan.so.1)
        if(NX_TEST_VULKAN_LIB)  # draws on whatever device there is; none: skipped
            add_executable(framegen_test tests/framegen_test.cpp runtime/src/nvn/nvn_framegen.cpp)
            target_include_directories(framegen_test PRIVATE runtime/include runtime/src runtime/src/nvn "${NX_TEST_VULKAN}")
            target_link_libraries(framegen_test PRIVATE "${NX_TEST_VULKAN_LIB}")
            add_test(NAME framegen COMMAND framegen_test)
            set_tests_properties(framegen PROPERTIES SKIP_RETURN_CODE 77)
        endif()
        add_executable(index_ahead_test tests/index_ahead_test.cpp runtime/src/nvn/nvn_index_ahead.cpp)
        target_include_directories(index_ahead_test PRIVATE runtime/include runtime/src runtime/src/nvn "${NX_TEST_VULKAN}")
        target_link_libraries(index_ahead_test PRIVATE Threads::Threads)
        add_test(NAME index_ahead COMMAND index_ahead_test)
        set_tests_properties(index_ahead PROPERTIES ENVIRONMENT NX_INDEX_AHEAD=1)
        add_executable(replay_thread_test tests/replay_thread_test.cpp runtime/src/nvn/nvn_worker.cpp
                       runtime/src/nvn/nvn_frames.cpp runtime/src/nvn/nvn_written.cpp runtime/src/nvn/nvn_dedup.cpp
                       runtime/src/nvn/nvn_janitor.cpp runtime/src/nvn/nvn_copy_threads.cpp runtime/src/nvn/nvn_index_ahead.cpp
                       runtime/src/nvn/nvn_kept_uploads.cpp)
        target_include_directories(replay_thread_test PRIVATE runtime/include runtime/src runtime/src/nvn "${NX_TEST_VULKAN}")
        target_link_libraries(replay_thread_test PRIVATE Threads::Threads)
        foreach(on 0 1)
            add_test(NAME replay_thread_${on} COMMAND replay_thread_test)
            set_tests_properties(replay_thread_${on} PROPERTIES
                                 ENVIRONMENT "NX_REPLAY_THREAD=${on};NX_COPY_THREADS=2;NX_RESULTS_CACHED=1")
        endforeach()
        foreach(lean 0 2 3 9)  # 1 is what the others run with
            add_test(NAME replay_thread_lean_${lean} COMMAND replay_thread_test 1500)
            set_tests_properties(replay_thread_lean_${lean} PROPERTIES
                                 ENVIRONMENT "NX_REPLAY_THREAD=1;NX_COPY_THREADS=2;NX_RESULTS_CACHED=1;NX_LEAN_RESULTS=${lean}")
        endforeach()
        add_test(NAME replay_thread_lean_1 COMMAND replay_thread_test 2200)
        set_tests_properties(replay_thread_lean_1 PROPERTIES
                             ENVIRONMENT "NX_REPLAY_THREAD=1;NX_COPY_THREADS=2;NX_RESULTS_CACHED=1;NX_LEAN_RESULTS=1")
        add_test(NAME replay_thread_early COMMAND replay_thread_test 300 600 300 600 2)
        set_tests_properties(replay_thread_early PROPERTIES
                             ENVIRONMENT "NX_REPLAY_THREAD=1;NX_COPY_THREADS=2;NX_PIPELINED=2;NX_EARLY_SUBMIT=2;NX_KEEP_UPLOADS=1")
        add_test(NAME replay_thread_late COMMAND replay_thread_test 300 600 300 600 2)
        set_tests_properties(replay_thread_late PROPERTIES
                             ENVIRONMENT "NX_REPLAY_THREAD=1;NX_COPY_THREADS=2;NX_PIPELINED=2;NX_EARLY_SUBMIT=1;NX_LATE_RESULTS=1")
    endif()
    if(WIN32)
        add_executable(memguard_test tests/memguard_test.cpp)
        target_link_libraries(memguard_test PRIVATE psapi)
        add_test(NAME memguard COMMAND memguard_test)
    endif()
endif()

# Native execution (runtime/src/nce): the game's own AArch64 code from the player's exefs runs on the host CPU, so the
# build holds no game code at all (Android and other AArch64 hosts). Without it, the recompiled modules are linked in.
option(NX_NCE "Run the game's own code from the player's exefs natively (AArch64 hosts): no recompiled code" OFF)
if(NX_NCE)
    if(NOT (ANDROID OR CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64|ARM64"))
        message(FATAL_ERROR "NX_NCE needs an AArch64 host (Android arm64-v8a)")
    endif()
    set(NX_GAME_LIBS "")
else()
    set(NX_GAME_LIBS game_main game_sdk)
endif()

# Without the generated code (a checkout with no game data) only the tests above are built.
file(GLOB NX_GEN_PROBE "${NX_GEN_DIR}/main/*.cpp")
if(NOT NX_GEN_PROBE AND NOT NX_NCE)
    message(WARNING "No generated code in ${NX_GEN_DIR}/main: building the unit tests only")
    return()
endif()

if(NOT NX_NCE)
foreach(mod main sdk)
    file(GLOB src CONFIGURE_DEPENDS "${NX_GEN_DIR}/${mod}/*.cpp")
    add_library(game_${mod} STATIC ${src})
    target_include_directories(game_${mod} PRIVATE runtime/include "${NX_GEN_DIR}/${mod}")
    if(ANDROID)
        # Hidden visibility: calls between recompiled functions are direct, not through the PLT.
        # armv8-a+crypto: cpu.h's AES/SHA paths need __ARM_FEATURE_AES/SHA2 (the NDK default armv8-a has neither).
        # Not armv8.2-a: Cortex-A53/A73 phones (Snapdragon 685) are ARMv8.0 and its LSE atomics were SIGILL; the
        # compiler's outline atomics still use LSE where the CPU has it.
        if(ANDROID_ABI STREQUAL "x86_64")  # the emulator on a PC: no FMA contraction, as the Linux build
            target_compile_options(game_${mod} PRIVATE -O2 -fPIC -fvisibility=hidden -fno-semantic-interposition
                                   -march=x86-64-v2 -ffp-contract=off)
        else()
            target_compile_options(game_${mod} PRIVATE -O2 -fPIC -fvisibility=hidden -fno-semantic-interposition
                                   -march=armv8-a+crypto)
        endif()
    elseif(APPLE)
        target_compile_options(game_${mod} PRIVATE -O2 -fvisibility=hidden)
    elseif(UNIX)
        # Linux x86-64: AVX2/FMA/BMI as the Windows build (/arch:AVX2); no FMA contraction, so a guest fmul + fadd
        # rounds twice, as on the Switch.
        target_compile_options(game_${mod} PRIVATE -O2 -fvisibility=hidden -march=x86-64-v3 -ffp-contract=off)
    endif()
endforeach()
endif()

set(NX_RUNTIME_SOURCES
    runtime/src/main.cpp
    runtime/src/sampler.cpp
    runtime/src/loader.cpp
    runtime/src/memory.cpp
    runtime/src/memory_wake.cpp
    runtime/src/kernel.cpp
    runtime/src/kernel_watch.cpp
    runtime/src/guest_profile.cpp
    runtime/src/ipc.cpp
    runtime/src/svc_am.cpp
    runtime/src/svc_set.cpp
    runtime/src/svc_misc.cpp
    runtime/src/svc_time.cpp
    runtime/src/svc_process.cpp
    runtime/src/hle_fs.cpp
    runtime/src/svc_account.cpp
    runtime/src/users.cpp
    runtime/src/hle_ro.cpp
    runtime/src/hle_vi.cpp
    runtime/src/hle_hid.cpp
    runtime/src/hle_net.cpp
    runtime/src/hle_audio.cpp
    runtime/src/hle_pl.cpp
    runtime/src/hle_fiber.cpp
    runtime/src/hle_movie.cpp
    runtime/src/diagnostics.cpp
    runtime/src/hle_opus.cpp
    runtime/src/input_script.cpp
    runtime/src/touch_layout.cpp
    runtime/src/perf_hint.cpp
    runtime/src/power_log.cpp
    runtime/src/frame_stats.cpp
    runtime/src/write_watch.cpp
    runtime/src/store_trap.cpp
    runtime/src/nvn/nvn_caps.cpp
    runtime/src/nvn/nvn_renderpass.cpp
    runtime/src/nvn/nvn_gpu_busy.cpp
    runtime/src/nvn/nvn_gpu_trail.cpp
    runtime/src/nvn/nvn_perf_test.cpp
    runtime/src/nvn/nvn_frame_rows.cpp
    runtime/src/nvn/nvn_even_pacing.cpp
    runtime/src/nvn/nvn_live_settings.cpp
    runtime/src/nvn/nvn_window_grab.cpp
    runtime/src/nvn/nvn_ui_quads.cpp
    runtime/src/nvn/nvn_gpu_probe.cpp
    runtime/src/nvn/nvn_janitor.cpp
    runtime/src/nvn/nvn_copy_threads.cpp
    runtime/src/nvn/nvn_index_ahead.cpp
    runtime/src/nvn/nvn_trace.cpp
    runtime/src/nvn/nvn_device.cpp
    runtime/src/nvn/nvn_objects.cpp
    runtime/src/nvn/nvn_incarnation.cpp
    runtime/src/nvn/nvn_texture_layout.cpp
    runtime/src/nvn/nvn_program.cpp
    runtime/src/nvn/nvn_queue.cpp
    runtime/src/nvn/nvn_cmd.cpp
    runtime/src/nvn/nvn_state.cpp
    runtime/src/nvn/nvn_format.cpp
    runtime/src/nvn/nvn_enums.cpp
    runtime/src/nvn/nvn_sampler.cpp
    runtime/src/nvn/nvn_sampler_objects.cpp
    runtime/src/nvn/nvn_draw_state.cpp
    runtime/src/nvn/nvn_occlusion.cpp
    runtime/src/nvn/nvn_raster.cpp
    runtime/src/nvn/nvn_worker.cpp
    runtime/src/nvn/nvn_shaders.cpp
    runtime/src/nvn/nvn_spirv_reflect.cpp
    runtime/src/nvn/nvn_tiling.cpp
    runtime/src/nvn/nvn_vk.cpp
    runtime/src/nvn/nvn_gpu_pick.cpp
    runtime/src/nvn/nvn_image.cpp
    runtime/src/nvn/nvn_frames.cpp
    runtime/src/nvn/nvn_dedup.cpp
    runtime/src/nvn/nvn_kept_uploads.cpp
    runtime/src/nvn/nvn_input_watch.cpp
    runtime/src/nvn/nvn_flicker_test.cpp
    runtime/src/nvn/nvn_skip_hidden.cpp
    runtime/src/nvn/nvn_pass_trim.cpp
    runtime/src/nvn/nvn_buffer_cache.cpp
    runtime/src/nvn/nvn_written.cpp
    runtime/src/nvn/nvn_replay.cpp
    runtime/src/nvn/nvn_debug.cpp
    runtime/src/nvn/nvn_binds.cpp
    runtime/src/nvn/nvn_copy.cpp
    runtime/src/nvn/nvn_upscale.cpp
    runtime/src/nvn/nvn_framegen.cpp
    runtime/src/nvn/nvn_pipeline.cpp
    runtime/src/nvn/nvn_dummy.cpp
    runtime/src/nvn/nvn_pipeline_cache.cpp
    runtime/src/nvn/nvn_upload.cpp
    runtime/src/nvn/nvn_astc.cpp
    runtime/src/nvn/nvn_spirv_lookup.cpp
    runtime/src/nvn/nvn_spirv_loops.cpp
    runtime/src/nvn/nvn_spirv_patch.cpp
    runtime/src/nvn/nvn_spirv_clip.cpp
    runtime/src/nvn/nvn_ultrawide.cpp
    runtime/src/nvn/nvn_present.cpp
    runtime/src/nvn/nvn_pipeline_cache.cpp
    runtime/src/nvn/nvn_bc.cpp
    runtime/src/nvn/nvn_draw.cpp
    runtime/src/nvn/nvn_sets.cpp
    runtime/src/nvn/nvn_clears.cpp
    runtime/src/nvn/nvn_mask_clear.cpp
    runtime/src/nvn/nvn_draw_trace.cpp
    runtime/src/vk_bridge.cpp
    runtime/src/vk_swapchain.cpp
    runtime/src/vk_gen.cpp
    runtime/src/vk_present.cpp
)
file(GLOB NX_GAME_SOURCES CONFIGURE_DEPENDS "${NX_GAME_DIR}/*.cpp")
list(APPEND NX_RUNTIME_SOURCES ${NX_GAME_SOURCES})
# The game read in place from the player's NSP/XCI (runtime/src/game_image.cpp): the importer's NCA/RomFS reader.
set(NX_IMPORTER_DIR "${CMAKE_SOURCE_DIR}/android/wonder/importer")
list(APPEND NX_RUNTIME_SOURCES runtime/src/game_image.cpp "${NX_IMPORTER_DIR}/nximport.cpp" "${NX_IMPORTER_DIR}/nxcrypto.cpp")
if(WIN32)  # its POSIX calls, on Windows (only these two files see the shim)
    set_source_files_properties("${NX_IMPORTER_DIR}/nximport.cpp" "${NX_IMPORTER_DIR}/nxcrypto.cpp" PROPERTIES
        INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/games/p5r/tools/win_compat"
        COMPILE_DEFINITIONS "_CRT_NONSTDC_NO_WARNINGS")
endif()
if(NX_NCE)
    list(APPEND NX_RUNTIME_SOURCES runtime/src/nce/nce.cpp runtime/src/nce/nso.cpp)
endif()

# Vulkan headers (the same registry version tools/gen_vk.py generated from). The loader comes with the GPU driver.
if(DEFINED ENV{VULKAN_SDK})
    set(NX_VULKAN_SDK "$ENV{VULKAN_SDK}" CACHE PATH "Vulkan SDK")
else()
    set(NX_VULKAN_SDK "C:/VulkanSDK/1.4.357.0" CACHE PATH "Vulkan SDK")
endif()

if(ANDROID)
    # NativeActivity app: lib<game>.so, entry android_main (android_native_app_glue).
    set(GLUE "${ANDROID_NDK}/sources/android/native_app_glue")
    add_library(${NX_GAME} SHARED ${NX_RUNTIME_SOURCES} runtime/src/platform_android.cpp
        runtime/src/platform_android_input.cpp runtime/src/platform_android_audio.cpp runtime/src/memguard_android.cpp
        "${GLUE}/android_native_app_glue.c")
    target_include_directories(${NX_GAME} PRIVATE runtime/include runtime/src "${NX_IMPORTER_DIR}" "${NX_GAME_DIR}" "${NX_VULKAN_SDK}/Include" "${GLUE}")
    # Our ANativeActivity_onCreate (platform_android.cpp) runs first, on the UI thread, then calls the glue's.
    set_source_files_properties("${GLUE}/android_native_app_glue.c" PROPERTIES
        COMPILE_DEFINITIONS "ANativeActivity_onCreate=glue_ANativeActivity_onCreate")
    target_link_libraries(${NX_GAME} PRIVATE ${NX_GAME_LIBS} android log aaudio mediandk)
    if(ANDROID_ABI STREQUAL "x86_64")
        target_compile_options(${NX_GAME} PRIVATE -fvisibility=hidden -fno-semantic-interposition -march=x86-64-v2 -ffp-contract=off)
    else()
        target_compile_options(${NX_GAME} PRIVATE -fvisibility=hidden -fno-semantic-interposition -march=armv8-a+crypto)
        # Custom GPU drivers (Turnip): libadrenotools opens a driver .so the user imported, in place of the system Vulkan
        # driver (platform_android.cpp). Its hook libraries (libhook_impl.so and the three *_hook.so) are packed in the
        # APK next to lib<game>.so (android/build_apk.ps1) and found through the app's nativeLibraryDir.
        set(BUILD_SHARED_LIBS OFF)
        set(CMAKE_POSITION_INDEPENDENT_CODE ON)
        add_subdirectory(third_party/libadrenotools adrenotools EXCLUDE_FROM_ALL)
        target_link_libraries(${NX_GAME} PRIVATE adrenotools)
        add_dependencies(${NX_GAME} hook_impl main_hook file_redirect_hook gsl_alloc_hook)
        target_compile_definitions(${NX_GAME} PRIVATE NX_CUSTOM_DRIVER=1)
    endif()
    # The glue's ANativeActivity_onCreate must be exported. 16 KB page alignment: Android 15+ devices with 16 KB pages.
    target_link_options(${NX_GAME} PRIVATE -u ANativeActivity_onCreate -Wl,-z,max-page-size=16384)
elseif(APPLE)
    # macOS: SDL3 (window, input, audio) and the Vulkan loader + MoltenVK from Homebrew
    # (brew install sdl3 vulkan-headers vulkan-loader molten-vk).
    find_package(SDL3 REQUIRED CONFIG)
    find_path(NX_VULKAN_INCLUDE vulkan/vulkan.h HINTS /opt/homebrew/include /usr/local/include)
    add_executable(${NX_GAME} ${NX_RUNTIME_SOURCES} runtime/src/platform_mac.cpp runtime/src/memguard_mac.cpp)
    target_include_directories(${NX_GAME} PRIVATE runtime/include runtime/src "${NX_IMPORTER_DIR}" "${NX_GAME_DIR}" "${NX_VULKAN_INCLUDE}")
    target_link_libraries(${NX_GAME} PRIVATE ${NX_GAME_LIBS} SDL3::SDL3)
    target_compile_options(${NX_GAME} PRIVATE -fvisibility=hidden)
    # The executable loads near 0x1_0000_0000, below the guest ranges (0x40_0000_0000 and up). The game runs on its
    # own thread with a 64 MiB stack (platform_mac.cpp), so the main thread's stack size does not matter.
elseif(UNIX)
    # Linux: SDL3 (window, input, audio) and the system Vulkan loader, as on macOS. SDL3 from the distribution or a
    # local build (-DCMAKE_PREFIX_PATH=<its install prefix>).
    find_package(SDL3 REQUIRED CONFIG)
    find_package(Threads REQUIRED)
    find_path(NX_VULKAN_INCLUDE vulkan/vulkan.h HINTS "${NX_VULKAN_SDK}/include" /usr/include /usr/local/include)
    add_executable(${NX_GAME} ${NX_RUNTIME_SOURCES} runtime/src/platform_linux.cpp runtime/src/memguard_linux.cpp)
    target_include_directories(${NX_GAME} PRIVATE runtime/include runtime/src "${NX_IMPORTER_DIR}" "${NX_GAME_DIR}" "${NX_VULKAN_INCLUDE}")
    target_link_libraries(${NX_GAME} PRIVATE ${NX_GAME_LIBS} SDL3::SDL3 Threads::Threads ${CMAKE_DL_LIBS})
    target_compile_options(${NX_GAME} PRIVATE -fvisibility=hidden -march=x86-64-v3 -ffp-contract=off)
    # The executable (PIE) loads near 0x55_5555_0000_0000, far above the guest ranges (0x40_0000_0000 and up). The
    # game runs on its own thread with a 64 MiB stack (platform_linux.cpp).
else()
    add_executable(${NX_GAME} ${NX_RUNTIME_SOURCES} runtime/src/platform_win.cpp runtime/src/memguard_win.cpp)
    target_include_directories(${NX_GAME} PRIVATE runtime/include runtime/src "${NX_IMPORTER_DIR}" "${NX_GAME_DIR}" "${NX_VULKAN_SDK}/Include")
    target_link_libraries(${NX_GAME} PRIVATE ${NX_GAME_LIBS} xinput xaudio2 ole32 psapi)
    # The runtime uses the portable C library (getenv, fopen, ...) on every host: no "_s" variants.
    target_compile_definitions(${NX_GAME} PRIVATE _CRT_SECURE_NO_WARNINGS _SILENCE_CXX20_U8PATH_DEPRECATION_WARNING)
    if(MSVC)
        # Keep host allocations low so the guest ranges (0x40_0000_0000..0x70_0000_0000) are always free; a big
        # main-thread stack (recompiled calls nest deeply); a link map for tools/symbolize.py.
        target_link_options(${NX_GAME} PRIVATE /STACK:67108864 /HIGHENTROPYVA:NO /MAP)
    endif()
endif()

# P5R's import on the phone (games/p5r/import, ImportActivity): the game file checked and its shaders extracted;
# the translation itself is libspirvharness.so (games/p5r/tools/build_harness_android.sh).
if(ANDROID AND NX_GAME STREQUAL "p5r")
    add_library(p5rimport SHARED games/p5r/import/p5r_import_jni.cpp games/p5r/import/p5r_shaders.cpp
        "${NX_IMPORTER_DIR}/nximport.cpp" "${NX_IMPORTER_DIR}/nxcrypto.cpp")
    target_include_directories(p5rimport PRIVATE "${NX_IMPORTER_DIR}" games/p5r/import)
    target_compile_options(p5rimport PRIVATE -O2 -fvisibility=hidden -march=armv8-a+crypto)
    target_link_libraries(p5rimport PRIVATE log dl)
    target_link_options(p5rimport PRIVATE -Wl,-z,max-page-size=16384)
endif()

# NieR's import on the phone (games/nier/import, ImportActivity): the base game and update 1.0.3 written to the data
# folder by the importer and the shaders extracted; the translation is libspirvharness.so built from this branch
# (games/nier/tools/build_harness_android.sh: NieR's translator, host subgroups of 128).
if(ANDROID AND NX_GAME STREQUAL "nier")
    target_sources(nier PRIVATE games/nier/import/nier_shaders.cpp)  # list_cpk, for games/nier/live.cpp
    add_library(nierimport SHARED games/nier/import/nier_import_jni.cpp games/nier/import/nier_shaders.cpp
        "${NX_IMPORTER_DIR}/nximport.cpp" "${NX_IMPORTER_DIR}/nxcrypto.cpp")
    target_sources(nierimport PRIVATE third_party/zstd/zstddeclib.c)  # NSZ/XCZ dumps
    target_include_directories(nierimport PRIVATE "${NX_IMPORTER_DIR}" games/nier/import third_party/zstd)
    target_compile_definitions(nierimport PRIVATE NXI_HAVE_ZSTD)
    target_compile_options(nierimport PRIVATE -O2 -fvisibility=hidden -march=armv8-a+crypto)
    target_link_libraries(nierimport PRIVATE log dl)
    target_link_options(nierimport PRIVATE -Wl,-z,max-page-size=16384)
endif()

# NX_RELEASE: the runtime and the game's glue only (the recompiled game code does not change with it).
if(NX_RELEASE)
    target_compile_definitions(${NX_GAME} PRIVATE NX_RELEASE)
endif()
if(NX_PUBLIC)
    target_compile_definitions(${NX_GAME} PRIVATE NX_PUBLIC)
endif()
if(NX_NCE)
    target_compile_definitions(${NX_GAME} PRIVATE NX_NCE=1)
endif()
if(NX_DIAGNOSTICS)
    target_compile_definitions(${NX_GAME} PRIVATE NX_DIAGNOSTICS=1)
    message(STATUS "NX_DIAGNOSTICS: unified diagnostics enabled")
endif()

# libopus (BSD) for hwopus (runtime/src/hle_opus.cpp), when its source is in private/third_party (P4AU's voices and
# music). Without it the decoder gives silence.
set(NX_OPUS_DIR "${CMAKE_SOURCE_DIR}/private/third_party/opus-1.5.2")
if(EXISTS "${NX_OPUS_DIR}/CMakeLists.txt")
    set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    set(OPUS_DISABLE_INTRINSICS ON CACHE BOOL "" FORCE)
    add_subdirectory("${NX_OPUS_DIR}" "${CMAKE_BINARY_DIR}/opus" EXCLUDE_FROM_ALL)
    target_link_libraries(${NX_GAME} PRIVATE opus)
    target_compile_definitions(${NX_GAME} PRIVATE NX_HAVE_OPUS)
endif()
