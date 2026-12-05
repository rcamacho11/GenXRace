cmake_minimum_required(VERSION 3.21)

project(GenXRace VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Gui Quick QuickControls2 QuickTest Sql Test)
qt_standard_project_setup(REQUIRES 6.8)

# ---------------------------------------------------------------------------
# Third-party libraries from scripts/fetch-deps.ps1. Each is optional: without it the build still
# works and the feature says what is missing (docs/ai.md, "Missing model").
# ---------------------------------------------------------------------------
set(GENXRACE_THIRD_PARTY ${CMAKE_CURRENT_SOURCE_DIR}/third_party)
set(GENXRACE_RUNTIME_DLLS "")

# whisper.cpp, built here as a static library, CPU only. OpenMP is off so idle threads do not
# spin while AC runs; AVX2 is on for any x64 CPU from the last ten years.
if(EXISTS ${GENXRACE_THIRD_PARTY}/whisper.cpp/CMakeLists.txt)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
    set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
    set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
    set(GGML_AVX ON CACHE BOOL "" FORCE)
    set(GGML_AVX2 ON CACHE BOOL "" FORCE)
    set(GGML_FMA ON CACHE BOOL "" FORCE)
    set(GGML_F16C ON CACHE BOOL "" FORCE)
    set(GGML_CCACHE OFF CACHE BOOL "" FORCE)
    add_subdirectory(${GENXRACE_THIRD_PARTY}/whisper.cpp ${CMAKE_BINARY_DIR}/whisper.cpp EXCLUDE_FROM_ALL)
    set(GENXRACE_HAVE_WHISPER ON)
endif()

if(EXISTS ${GENXRACE_THIRD_PARTY}/SDL3/cmake/SDL3Config.cmake)
    find_package(SDL3 CONFIG REQUIRED PATHS ${GENXRACE_THIRD_PARTY}/SDL3/cmake NO_DEFAULT_PATH)
    list(APPEND GENXRACE_RUNTIME_DLLS ${GENXRACE_THIRD_PARTY}/SDL3/lib/x64/SDL3.dll)
    set(GENXRACE_HAVE_SDL3 ON)
endif()

if(EXISTS ${GENXRACE_THIRD_PARTY}/sherpa-onnx/include/sherpa-onnx/c-api/c-api.h)
    add_library(sherpa_onnx_c SHARED IMPORTED)
    set_target_properties(sherpa_onnx_c PROPERTIES
        IMPORTED_IMPLIB ${GENXRACE_THIRD_PARTY}/sherpa-onnx/lib/sherpa-onnx-c-api.lib
        IMPORTED_LOCATION ${GENXRACE_THIRD_PARTY}/sherpa-onnx/lib/sherpa-onnx-c-api.dll
        INTERFACE_INCLUDE_DIRECTORIES ${GENXRACE_THIRD_PARTY}/sherpa-onnx/include)
    list(APPEND GENXRACE_RUNTIME_DLLS
        ${GENXRACE_THIRD_PARTY}/sherpa-onnx/lib/sherpa-onnx-c-api.dll
        ${GENXRACE_THIRD_PARTY}/sherpa-onnx/lib/onnxruntime.dll
        ${GENXRACE_THIRD_PARTY}/sherpa-onnx/lib/onnxruntime_providers_shared.dll)
    set(GENXRACE_HAVE_SHERPA ON)
endif()

if(EXISTS ${GENXRACE_THIRD_PARTY}/miniaudio/miniaudio.h)
    set(GENXRACE_HAVE_MINIAUDIO ON)
endif()

if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/W4> $<$<COMPILE_LANGUAGE:CXX>:/permissive-> /utf-8)
endif()

# ---------------------------------------------------------------------------
# genxrace_core: everything that is not QML. Linked by the app, the tests and genxrace-seed.
# ---------------------------------------------------------------------------
qt_add_library(genxrace_core STATIC
    src/app/DataPaths.cpp src/app/DataPaths.h
    src/coach/AnalysisWorker.cpp src/coach/AnalysisWorker.h
    src/coach/CoachEngine.cpp src/coach/CoachEngine.h
    src/coach/CornerMap.cpp src/coach/CornerMap.h
    src/coach/RacingLine.cpp src/coach/RacingLine.h
    src/coach/SpeechScheduler.cpp src/coach/SpeechScheduler.h
    src/content/AcJson.cpp src/content/AcJson.h
    src/content/ContentCatalog.cpp src/content/ContentCatalog.h
    src/content/FastLaneAi.cpp src/content/FastLaneAi.h
    src/content/SectionsIni.cpp src/content/SectionsIni.h
    src/engineer/EngineerBridge.cpp src/engineer/EngineerBridge.h
    src/engineer/EngineerStream.cpp src/engineer/EngineerStream.h
    src/laps/LapRecorder.cpp src/laps/LapRecorder.h
    src/store/Database.cpp src/store/Database.h
    src/store/LapSamples.cpp src/store/LapSamples.h
    src/store/ProfileStore.cpp src/store/ProfileStore.h
    src/store/SessionExporter.cpp src/store/SessionExporter.h
    src/store/SessionStore.cpp src/store/SessionStore.h
    src/telemetry/AcSharedMemory.h
    src/telemetry/SessionState.cpp src/telemetry/SessionState.h
    src/telemetry/SharedMemoryReader.cpp src/telemetry/SharedMemoryReader.h
    src/telemetry/TelemetryFrame.h
    src/telemetry/TelemetryReader.cpp src/telemetry/TelemetryReader.h
    src/voice/AudioIo.cpp src/voice/AudioIo.h
    src/voice/InputBinder.cpp src/voice/InputBinder.h
    src/voice/MiniaudioImpl.cpp
    src/voice/Speaker.cpp src/voice/Speaker.h
    src/voice/Transcriber.cpp src/voice/Transcriber.h
    src/voice/VoiceWorker.cpp src/voice/VoiceWorker.h
)
target_include_directories(genxrace_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(genxrace_core PUBLIC Qt6::Core Qt6::Sql)
if(GENXRACE_HAVE_WHISPER)
    target_compile_definitions(genxrace_core PUBLIC GENXRACE_HAVE_WHISPER)
    target_link_libraries(genxrace_core PRIVATE whisper)
endif()
if(GENXRACE_HAVE_SDL3)
    target_compile_definitions(genxrace_core PUBLIC GENXRACE_HAVE_SDL3)
    target_link_libraries(genxrace_core PRIVATE SDL3::SDL3)
endif()
if(GENXRACE_HAVE_SHERPA)
    target_compile_definitions(genxrace_core PUBLIC GENXRACE_HAVE_SHERPA)
    target_link_libraries(genxrace_core PRIVATE sherpa_onnx_c)
endif()
if(GENXRACE_HAVE_MINIAUDIO)
    target_compile_definitions(genxrace_core PUBLIC GENXRACE_HAVE_MINIAUDIO)
    target_include_directories(genxrace_core SYSTEM PRIVATE ${GENXRACE_THIRD_PARTY}/miniaudio)
    # miniaudio's implementation is third-party code: keep its warnings out of the build log.
    set_source_files_properties(src/voice/MiniaudioImpl.cpp PROPERTIES COMPILE_OPTIONS "/W0")
endif()
if(WIN32)
    target_link_libraries(genxrace_core PRIVATE user32)
endif()

# Numbered schema migrations (Database, at :/genxrace/migrations) and the coaching rules Claude is
# started with (EngineerBridge, at :/genxrace/engineer/coaching-rules.md).
qt_add_resources(genxrace_core "migrations"
    PREFIX /genxrace
    BASE src/store
    FILES
        src/store/migrations/0001_init.sql
        src/store/migrations/0002_corner_time.sql
)
qt_add_resources(genxrace_core "engineer"
    PREFIX /genxrace
    FILES
        engineer/coaching-rules.md
)

# ---------------------------------------------------------------------------
# genxrace_seed: the dev data set and genxrace-seed's logic, with copies of real Assetto Corsa
# files as resources. Linked by genxrace-seed and the tests only, never by GenXRace.exe.
# ---------------------------------------------------------------------------
qt_add_library(genxrace_seed STATIC
    src/seed/SeedData.cpp
    src/seed/SeedData.h
    src/seed/Seeder.cpp
    src/seed/Seeder.h
)
target_link_libraries(genxrace_seed PUBLIC genxrace_core)
qt_add_resources(genxrace_seed "fixtures"
    PREFIX /genxrace/fixtures
    BASE tests/fixtures
    FILES
        tests/fixtures/ac/cars/abarth500/ui/ui_car.json
        tests/fixtures/ac/cars/ks_ferrari_488_gt3/ui/ui_car.json
        tests/fixtures/ac/cars/ks_mazda_mx5_cup/ui/ui_car.json
        tests/fixtures/ac/cars/ks_porsche_cayman_gt4_clubsport/ui/ui_car.json
        tests/fixtures/ac/tracks/ks_brands_hatch/gp/data/sections.ini
        tests/fixtures/ac/tracks/ks_brands_hatch/indy/data/sections.ini
        tests/fixtures/ac/tracks/ks_brands_hatch/ui/gp/ui_track.json
        tests/fixtures/ac/tracks/ks_brands_hatch/ui/indy/ui_track.json
        tests/fixtures/ac/tracks/spa/data/sections.ini
        tests/fixtures/ac/tracks/spa/ui/ui_track.json
)

# ---------------------------------------------------------------------------
# genxrace_ui: the QML module "GenXRace" (pages, components, theme, the App singleton and the
# chart items) with its fonts and icon as resources. Linked by the app and by the tests.
# ---------------------------------------------------------------------------
qt_add_library(genxrace_ui STATIC
    src/app/Fonts.cpp
    src/app/Fonts.h
)

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(genxrace_ui
    URI GenXRace
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/qml/GenXRace
    SOURCES
        src/app/AppController.cpp src/app/AppController.h
        src/app/ChartItems.cpp src/app/ChartItems.h
        src/app/TrackMapData.cpp src/app/TrackMapData.h
    QML_FILES
        qml/Main.qml
        qml/Hud.qml
        qml/Theme.qml
        qml/components/Card.qml
        qml/components/EngineerFeedItem.qml
        qml/components/EngineerSwitch.qml
        qml/components/HudCaptions.qml
        qml/components/HudNextCorner.qml
        qml/components/HudTelemetry.qml
        qml/components/LapChart.qml
        qml/components/MaterialIcon.qml
        qml/components/NavRail.qml
        qml/components/PageHeader.qml
        qml/components/PushToTalkBar.qml
        qml/components/SectorBar.qml
        qml/components/Segmented.qml
        qml/components/SettingRow.qml
        qml/components/StatTile.qml
        qml/components/StatusChip.qml
        qml/components/TextButton.qml
        qml/components/TraceChart.qml
        qml/components/TrackMap.qml
        qml/components/TrackMapDetail.qml
        qml/components/TyreCell.qml
        qml/pages/BindButtonDialog.qml
        qml/pages/ConfirmDialog.qml
        qml/pages/ExportDialog.qml
        qml/pages/LivePage.qml
        qml/pages/ReviewPage.qml
        qml/pages/SessionsPage.qml
        qml/pages/SettingsPage.qml
    RESOURCES
        assets/genxrace-app-icon.png
        assets/genxrace.ico
        assets/fonts/TitilliumWeb-Regular.ttf
        assets/fonts/TitilliumWeb-SemiBold.ttf
        assets/fonts/TitilliumWeb-Bold.ttf
        assets/fonts/MaterialSymbolsRounded.ttf
)

target_include_directories(genxrace_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
# The generated QML type registration includes the headers by file name.
target_include_directories(genxrace_ui PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/app)
target_link_libraries(genxrace_ui PUBLIC Qt6::Gui Qt6::Quick genxrace_core)

# ---------------------------------------------------------------------------
# GenXRace.exe
# ---------------------------------------------------------------------------
configure_file(src/app/genxrace.rc.in ${CMAKE_CURRENT_BINARY_DIR}/genxrace.rc @ONLY)

qt_add_executable(GenXRace WIN32
    src/app/main.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/genxrace.rc
)
target_compile_definitions(GenXRace PRIVATE GENXRACE_VERSION="${PROJECT_VERSION}")
target_link_libraries(GenXRace PRIVATE genxrace_core genxrace_ui genxrace_uiplugin
    Qt6::Quick Qt6::QuickControls2)
set_target_properties(GenXRace PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# The third-party DLLs go next to GenXRace.exe and next to the tests.
foreach(dll IN LISTS GENXRACE_RUNTIME_DLLS)
    add_custom_command(TARGET GenXRace POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${dll} ${CMAKE_BINARY_DIR}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/tests
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${dll} ${CMAKE_BINARY_DIR}/tests)
endforeach()

# ---------------------------------------------------------------------------
# genxrace-seed.exe: resets a profile to the dev data set (docs/testing.md). A dev tool, built
# next to GenXRace.exe so it shares the deployed Qt runtime; never part of a release install.
# ---------------------------------------------------------------------------
qt_add_executable(genxrace-seed tools/seed/main.cpp)
target_compile_definitions(genxrace-seed PRIVATE GENXRACE_VERSION="${PROJECT_VERSION}")
target_link_libraries(genxrace-seed PRIVATE genxrace_seed)
# A console program, so it prints its counts and PowerShell waits for its exit code.
set_target_properties(genxrace-seed PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
    WIN32_EXECUTABLE FALSE)
add_dependencies(genxrace-seed GenXRace)

# ---------------------------------------------------------------------------
# engineer-check.exe: a hand check of the real Claude Code connection (docs/testing.md, "What
# stays checked by hand"). Never run by ctest, never shipped.
# ---------------------------------------------------------------------------
qt_add_executable(engineer-check tools/engineer-check/main.cpp)
target_link_libraries(engineer-check PRIVATE genxrace_core)
set_target_properties(engineer-check PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
    WIN32_EXECUTABLE FALSE)
add_dependencies(engineer-check GenXRace)

# ---------------------------------------------------------------------------
# Unit tests (ctest --test-dir build)
# ---------------------------------------------------------------------------
enable_testing()

function(genxrace_add_test name)
    qt_add_executable(${name} tests/${name}.cpp)
    target_link_libraries(${name} PRIVATE genxrace_core genxrace_ui genxrace_uiplugin
        Qt6::Quick Qt6::QuickControls2 Qt6::Test)
    target_compile_definitions(${name} PRIVATE
        GENXRACE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
    add_dependencies(${name} GenXRace)
    # Run from the exe folder: build\ holds the deployed Qt runtime, which must not mix with
    # the Qt install that the tests load.
    add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
    # Qt DLLs and QML plugins come from the Qt install, so ctest works from any shell.
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endfunction()

genxrace_add_test(tst_shell)
genxrace_add_test(tst_datapaths)
genxrace_add_test(tst_store)
genxrace_add_test(tst_seed)
target_link_libraries(tst_seed PRIVATE genxrace_seed)
genxrace_add_test(tst_content)
genxrace_add_test(tst_laps)
genxrace_add_test(tst_coach)
genxrace_add_test(tst_line)
target_link_libraries(tst_coach PRIVATE genxrace_seed)
genxrace_add_test(tst_engineer)
genxrace_add_test(tst_export)
target_link_libraries(tst_export PRIVATE genxrace_seed)
# The voice models round trip; skipped without models/. Loads 470 MB of models, so it is slow.
genxrace_add_test(tst_voice)
set_tests_properties(tst_voice PROPERTIES TIMEOUT 180)
# The live path end to end against a simulated AC; real time, so it takes about a minute.
genxrace_add_test(tst_live)
set_tests_properties(tst_live PROPERTIES TIMEOUT 180)

# Switching the colour scheme needs a real platform plugin. This function opens no window.
add_test(NAME tst_shell_colorscheme COMMAND tst_shell themeFollowsColorScheme
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
set_tests_properties(tst_shell_colorscheme PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=windows"
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")

# ---------------------------------------------------------------------------
# UI tests (Qt Quick Test): tests/ui/tst_*.qml against the real Main.qml.
# Grabbing screens needs a real scene graph, so this runs on the windows platform
# and shows a window for a few seconds. Screenshots: build/tests/screenshots.
# ---------------------------------------------------------------------------
qt_add_executable(tst_ui tests/ui/tst_ui.cpp)
target_link_libraries(tst_ui PRIVATE genxrace_seed genxrace_core genxrace_ui genxrace_uiplugin
    Qt6::Quick Qt6::QuickControls2 Qt6::QuickTest)
target_compile_definitions(tst_ui PRIVATE
    QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/ui"
    GENXRACE_SCREENSHOT_DIR="${CMAKE_BINARY_DIR}/tests/screenshots")
set_target_properties(tst_ui PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
add_dependencies(tst_ui GenXRace)
add_test(NAME tst_ui COMMAND tst_ui WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
# A UI run takes about 20 s; the timeout makes a stuck window fail the gate instead of hanging it.
set_tests_properties(tst_ui PROPERTIES
    TIMEOUT 180
    ENVIRONMENT "QT_QPA_PLATFORM=windows"
    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
