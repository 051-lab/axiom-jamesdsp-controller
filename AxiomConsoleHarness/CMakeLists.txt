cmake_minimum_required(VERSION 3.16)
project(JamesDSPConsole LANGUAGES C CXX)

if(NOT WIN32)
    message(FATAL_ERROR "JamesDSPConsole requires a Windows target toolchain")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Release packages must not require the VC redistributable for the native processor.
# Keep the existing dynamic debug CRT for instrumented test builds.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:DebugDLL>")

set(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(JDSP_SHARED_CORE_ROOT "${REPO_ROOT}/third_party/JamesDSPManager" CACHE PATH "Pinned shared JamesDSPManager checkout")
set(JDSP_QUALIFIED_CORE "4cfbcb0dadfece8613618ab6719ca255eb70a992")
if(NOT EXISTS "${JDSP_SHARED_CORE_ROOT}/Main/libjamesdsp/jni/jamesdsp/jdsp/Effects/liveprogRuntime.c")
    message(FATAL_ERROR "Qualified shared core missing; initialize third_party/JamesDSPManager")
endif()
find_package(Git REQUIRED)
execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${JDSP_SHARED_CORE_ROOT}" rev-parse HEAD
    RESULT_VARIABLE JDSP_GIT_RESULT OUTPUT_VARIABLE JDSP_CORE_REVISION OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT JDSP_GIT_RESULT EQUAL 0 OR NOT JDSP_CORE_REVISION STREQUAL JDSP_QUALIFIED_CORE)
    message(FATAL_ERROR "Shared core is not the qualified pin ${JDSP_QUALIFIED_CORE}")
endif()
execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${JDSP_SHARED_CORE_ROOT}" status --porcelain
    RESULT_VARIABLE JDSP_STATUS_RESULT OUTPUT_VARIABLE JDSP_CORE_STATUS OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT JDSP_STATUS_RESULT EQUAL 0 OR NOT JDSP_CORE_STATUS STREQUAL "")
    message(FATAL_ERROR "Shared core checkout must be clean")
endif()
set(JDSP_PATH "${JDSP_SHARED_CORE_ROOT}/Main/libjamesdsp/jni/jamesdsp")
set(WIN_APP "${REPO_ROOT}/JamesDSP-Windows")

file(GLOB_RECURSE JDSP_SOURCES CONFIGURE_DEPENDS "${JDSP_PATH}/jdsp/*.c")
list(APPEND JDSP_SOURCES "${JDSP_PATH}/cpthread.c")
list(FILTER JDSP_SOURCES EXCLUDE REGEX ".*eel2/cpthread.c")

add_library(AxiomJamesDSPCore STATIC
    ${JDSP_SOURCES}
    "${WIN_APP}/src/WindowsLiveprogOutput.cpp"
)

target_include_directories(AxiomJamesDSPCore PUBLIC
    "${WIN_APP}/src"
    "${WIN_APP}/src/compat"
    "${JDSP_PATH}"
    "${JDSP_PATH}/jdsp"
    "${JDSP_PATH}/jdsp/Effects/eel2"
    "${JDSP_SHARED_CORE_ROOT}/Main/libjamesdsp"
)

target_compile_definitions(AxiomJamesDSPCore PUBLIC
    WIN32
    _WIN32
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    CUSTOM_CMD
)

set_target_properties(AxiomJamesDSPCore PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
if(MSVC)
    target_compile_options(AxiomJamesDSPCore PUBLIC /fp:strict)
    target_compile_options(AxiomJamesDSPCore PRIVATE $<$<COMPILE_LANGUAGE:C>:/experimental:c11atomics>)
else()
    message(FATAL_ERROR "This Windows qualification currently requires the validated MSVC toolchain")
endif()

add_executable(AxiomJamesDSPConsole
    "${WIN_APP}/src/main.cpp"
    "${WIN_APP}/src/DspConfig.cpp"
)
target_link_libraries(AxiomJamesDSPConsole PRIVATE
    AxiomJamesDSPCore
    avrt
    ole32
    winmm
    mmdevapi
)
if(MSVC)
    target_compile_options(AxiomJamesDSPConsole PRIVATE /EHsc /bigobj)
endif()
set_target_properties(AxiomJamesDSPConsole PROPERTIES OUTPUT_NAME JamesDSPConsole)

add_library(AxiomLiveprogSession STATIC "${WIN_APP}/src/ControllerProtocol.cpp" "${WIN_APP}/src/LiveprogSession.cpp" "${WIN_APP}/src/DspControlWorker.cpp")
target_link_libraries(AxiomLiveprogSession PUBLIC AxiomJamesDSPCore bcrypt)
target_link_libraries(AxiomJamesDSPConsole PRIVATE AxiomLiveprogSession)
target_compile_options(AxiomLiveprogSession PRIVATE /EHsc)

include(CTest)
if(BUILD_TESTING)
    add_executable(JamesDSPRenderStreamFormatTests tests/render_stream_format_tests.cpp)
    target_include_directories(JamesDSPRenderStreamFormatTests PRIVATE "${WIN_APP}/src")
    target_compile_options(JamesDSPRenderStreamFormatTests PRIVATE /EHsc /fp:strict)
    add_test(NAME render_stream_format COMMAND JamesDSPRenderStreamFormatTests)
    add_executable(JamesDSPAudioHealthTests tests/audio_health_tests.cpp)
    target_include_directories(JamesDSPAudioHealthTests PRIVATE "${WIN_APP}/src")
    target_compile_options(JamesDSPAudioHealthTests PRIVATE /EHsc /fp:strict)
    add_test(NAME audio_health COMMAND JamesDSPAudioHealthTests)
    add_executable(JamesDSPControllerProtocolTests tests/controller_protocol_tests.cpp "${WIN_APP}/src/DspConfig.cpp")
    target_link_libraries(JamesDSPControllerProtocolTests PRIVATE AxiomLiveprogSession winmm)
    target_compile_options(JamesDSPControllerProtocolTests PRIVATE /EHsc)
    add_test(NAME controller_protocol COMMAND JamesDSPControllerProtocolTests "${CMAKE_CURRENT_BINARY_DIR}/native-protocol-events.jsonl")
    add_executable(JamesDSPLiveprogLifecycleTests tests/liveprog_lifecycle_tests.cpp)
    target_link_libraries(JamesDSPLiveprogLifecycleTests PRIVATE AxiomLiveprogSession winmm)
    target_compile_options(JamesDSPLiveprogLifecycleTests PRIVATE /EHsc)
    add_test(NAME liveprog_lifecycle COMMAND JamesDSPLiveprogLifecycleTests)
    add_test(NAME liveprog_lifecycle_failed_check COMMAND JamesDSPLiveprogLifecycleTests --intentional-failure)
    set_tests_properties(liveprog_lifecycle_failed_check PROPERTIES WILL_FAIL TRUE)
    add_executable(JamesDSPLiveprogOutputTests tests/liveprog_output_tests.cpp)
    target_link_libraries(JamesDSPLiveprogOutputTests PRIVATE AxiomLiveprogSession winmm)
    target_compile_options(JamesDSPLiveprogOutputTests PRIVATE /EHsc)
    add_test(NAME liveprog_output COMMAND JamesDSPLiveprogOutputTests)
    add_test(NAME liveprog_output_failed_check COMMAND JamesDSPLiveprogOutputTests --intentional-failure)
    set_tests_properties(liveprog_output_failed_check PROPERTIES WILL_FAIL TRUE)
    add_executable(JamesDSPLiveprogSessionTests tests/liveprog_session_tests.cpp "${WIN_APP}/src/DspConfig.cpp")
    target_link_libraries(JamesDSPLiveprogSessionTests PRIVATE AxiomLiveprogSession winmm)
    target_compile_options(JamesDSPLiveprogSessionTests PRIVATE /EHsc)
    add_test(NAME liveprog_session COMMAND JamesDSPLiveprogSessionTests)
    add_test(NAME liveprog_session_failed_check COMMAND JamesDSPLiveprogSessionTests --intentional-failure)
    set_tests_properties(liveprog_session_failed_check PROPERTIES WILL_FAIL TRUE)

    add_executable(JamesDSPPackedPcmTests
        "${JDSP_SHARED_CORE_ROOT}/tests/native/packed_pcm_test.c")
    target_include_directories(JamesDSPPackedPcmTests PRIVATE "${JDSP_SHARED_CORE_ROOT}/tests/native")
    target_compile_options(JamesDSPPackedPcmTests PRIVATE /experimental:c11atomics)
    target_link_libraries(JamesDSPPackedPcmTests PRIVATE AxiomJamesDSPCore winmm)
    add_test(NAME packed_pcm COMMAND JamesDSPPackedPcmTests)
    add_test(NAME packed_pcm_failed_check COMMAND JamesDSPPackedPcmTests --intentional-failure)
    set_tests_properties(packed_pcm_failed_check PROPERTIES WILL_FAIL TRUE)

    add_executable(AxiomJamesDSPNativeTests
        "${CMAKE_CURRENT_LIST_DIR}/tests/liveprog_native_tests.cpp"
    )
    target_link_libraries(AxiomJamesDSPNativeTests PRIVATE AxiomJamesDSPCore winmm)
    if(MSVC)
        target_compile_options(AxiomJamesDSPNativeTests PRIVATE /EHsc /bigobj)
    endif()
    add_test(NAME liveprog_native COMMAND AxiomJamesDSPNativeTests)

    add_executable(JamesDSPDarwinNativeTests
        "${CMAKE_CURRENT_LIST_DIR}/tests/darwin_native_tests.cpp"
        "${WIN_APP}/src/DspConfig.cpp"
    )
    target_link_libraries(JamesDSPDarwinNativeTests PRIVATE AxiomLiveprogSession winmm)
    if(MSVC)
        target_compile_options(JamesDSPDarwinNativeTests PRIVATE /EHsc /bigobj)
    endif()
    add_test(NAME darwin_native COMMAND JamesDSPDarwinNativeTests)

    add_executable(JamesDSPDragonEngineTests
        "${CMAKE_CURRENT_LIST_DIR}/tests/dragon_engine_test.cpp"
    )
    target_link_libraries(JamesDSPDragonEngineTests PRIVATE AxiomLiveprogSession winmm)
    if(MSVC)
        target_compile_options(JamesDSPDragonEngineTests PRIVATE /EHsc /bigobj)
    endif()
    set(JDSP_DRAGON_SCRIPT "" CACHE FILEPATH "Explicit external Dragon EEL fixture; absent fixture is an unexecuted gate")
    add_test(NAME dragon_engine_signal COMMAND JamesDSPDragonEngineTests ${JDSP_DRAGON_SCRIPT})
    set_tests_properties(dragon_engine_signal PROPERTIES SKIP_RETURN_CODE 77)
    set(JDSP_LEGACY_DRAGON_SCRIPT "" CACHE FILEPATH "Original no-slider Dragon fixture for explicit reload-required qualification")
    add_test(NAME dragon_legacy_control_policy COMMAND JamesDSPDragonEngineTests ${JDSP_LEGACY_DRAGON_SCRIPT} --legacy-control-policy)
    set_tests_properties(dragon_legacy_control_policy PROPERTIES SKIP_RETURN_CODE 77)
endif()
