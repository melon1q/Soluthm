cmake_minimum_required(VERSION 3.24)
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(BmsPlayerCpp LANGUAGES CXX)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/BuildArtifacts")
set(CMAKE_PDB_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/BuildArtifacts")
option(BMS_ENABLE_NVIDIA_REFLEX "Enable optional NVIDIA Reflex driver integration" ON)
if(NOT BMS_ENABLE_NVIDIA_REFLEX)
    add_compile_definitions(BMS_DISABLE_NVIDIA_REFLEX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(/utf-8 /W4 /permissive- /bigobj /EHsc /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX)

# Song imports retain nested source directories and add temporary copy names.
# Opt all executables (including integration tests) into Windows long paths.
add_link_options("/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/src/long-paths.manifest")

enable_testing()

set(lr2_shader_files third_party/fsr1/ffx_a.h third_party/fsr1/ffx_fsr1.h src/Lr2Hybrid.hlsl)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${lr2_shader_files})
get_filename_component(lr2_windows_kits "[HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows Kits\\Installed Roots;KitsRoot10]" ABSOLUTE)
find_program(BMS_FXC fxc HINTS
    "${lr2_windows_kits}/bin/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}/x64"
    "$ENV{WindowsSdkDir}/bin/$ENV{WindowsSDKVersion}/x64")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
if(BMS_FXC)
    foreach(stage vertex pixel easu rcas)
        if(stage STREQUAL "vertex")
            set(profile vs_5_0)
        else()
            set(profile ps_5_0)
        endif()
        execute_process(COMMAND "${BMS_FXC}" /nologo /O3 /T "${profile}" /E "${stage}Main"
            /I "${CMAKE_CURRENT_SOURCE_DIR}/third_party/fsr1"
            /Fh "${CMAKE_CURRENT_BINARY_DIR}/generated/Lr2Hybrid_${stage}.h" /Vn "lr2Hybrid_${stage}"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/Lr2Hybrid.hlsl" COMMAND_ERROR_IS_FATAL ANY)
    endforeach()
    set(BMS_HAS_LR2_HYBRID 1)
else()
    set(BMS_HAS_LR2_HYBRID 0)
    message(WARNING "Windows SDK fxc was not found. LR2 hybrid and BGA FSR1 will use their fallback filters.")
endif()
configure_file(cmake/Lr2HybridShaders.h.in generated/Lr2HybridShaders.h @ONLY)
include_directories("${CMAKE_CURRENT_BINARY_DIR}/generated")

enable_language(RC)

include(cmake/RustSongSelection.cmake)

include(cmake/PerformanceLibraries.cmake)
include(cmake/RmlSongList.cmake)

add_executable(BmsResultFadeTests tests/ResultFadeTests.cpp)
target_include_directories(BmsResultFadeTests PRIVATE src)
add_test(NAME BmsResultFadeTests COMMAND BmsResultFadeTests)

add_executable(BmsGpuTests tests/GpuTests.cpp)
target_include_directories(BmsGpuTests PRIVATE src)
add_test(NAME BmsGpuTests COMMAND BmsGpuTests)
add_test(NAME BmsHybridViewportTests COMMAND BmsGpuTests --hybrid-viewport)
add_test(NAME BmsLr2UpscaleGpuTests COMMAND BmsGpuTests --lr2-upscale)
add_executable(BmsLowLatencyTests tests/LowLatencyTests.cpp)
target_include_directories(BmsLowLatencyTests PRIVATE src)
add_test(NAME BmsLowLatencyTests COMMAND BmsLowLatencyTests)
add_executable(BmsPitchStretchTests tests/PitchStretchTests.cpp)
target_include_directories(BmsPitchStretchTests PRIVATE src)
add_test(NAME BmsPitchStretchTests COMMAND BmsPitchStretchTests)

add_library(bms_core STATIC src/BmsParser.cpp src/SongLibrary.cpp src/SongCatalog.cpp src/RustBackend.cpp src/PatternAnalysis.cpp)
target_sources(bms_core PRIVATE src/Mpeg1Video.cpp)
include(cmake/SkinSystem.cmake)
target_include_directories(bms_core PUBLIC src)

add_library(bms_song_selection STATIC ${BMS_SONG_SELECTION_SOURCE})
target_include_directories(bms_song_selection PUBLIC src)
target_link_libraries(bms_song_selection PUBLIC bms_core)
if(BMS_ENABLE_RUST_SONG_SELECTION)
    target_include_directories(bms_song_selection PRIVATE ${BMS_SONG_SELECTION_INCLUDE_DIRS})
    target_link_libraries(bms_song_selection PRIVATE
        "$<$<NOT:$<CONFIG:Debug>>:bms_rust_song_selection_native>"
        "$<$<NOT:$<CONFIG:Debug>>:ws2_32;userenv;ntdll;dbghelp;kernel32>")
endif()

add_executable(BmsPlayer WIN32
    src/Main.cpp
    src/AudioEngine.cpp
    src/SystemResources.cpp
    src/app.rc
)
target_link_libraries(BmsPlayer PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
target_link_libraries(BmsPlayer PRIVATE soluthm_skin_render)
target_compile_definitions(BmsPlayer PRIVATE BMS_ENABLE_SKIN_BINDINGS)

# Explicitly opt in: a different executable and settings file for the test branch.
add_executable(BmsPlayerTest EXCLUDE_FROM_ALL WIN32 src/Main.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
set_target_properties(BmsPlayerTest PROPERTIES OUTPUT_NAME "BmsPlayer-Test")
target_compile_definitions(BmsPlayerTest PRIVATE BMS_FRAME_DIAGNOSTICS)
target_link_libraries(BmsPlayerTest PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
add_executable(BmsFrameStatisticsTests tests/FrameStatisticsTests.cpp)
target_include_directories(BmsFrameStatisticsTests PRIVATE src)
add_test(NAME BmsFrameStatisticsTests COMMAND BmsFrameStatisticsTests)
add_executable(BmsPresentationDiagnosticsTests tests/PresentationDiagnosticsTests.cpp)
target_include_directories(BmsPresentationDiagnosticsTests PRIVATE src)
add_test(NAME BmsPresentationDiagnosticsTests COMMAND BmsPresentationDiagnosticsTests)
add_executable(BmsDirtyRectTests tests/DirtyRectTests.cpp)
target_include_directories(BmsDirtyRectTests PRIVATE src)
target_link_libraries(BmsDirtyRectTests PRIVATE gdi32)
add_test(NAME BmsDirtyRectTests COMMAND BmsDirtyRectTests)
add_executable(BmsVideoNv12Tests tests/VideoNv12Tests.cpp)
target_include_directories(BmsVideoNv12Tests PRIVATE src)
add_test(NAME BmsVideoNv12Tests COMMAND BmsVideoNv12Tests)

add_executable(BmsDiagnosticsTests tests/DiagnosticsTests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
target_compile_definitions(BmsDiagnosticsTests PRIVATE BMS_FRAME_DIAGNOSTICS)
target_link_libraries(BmsDiagnosticsTests PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
add_test(NAME BmsDiagnosticsTests COMMAND BmsDiagnosticsTests ${CMAKE_CURRENT_BINARY_DIR}/Validation/Diagnostics)

add_executable(BmsPlayerProfile EXCLUDE_FROM_ALL WIN32 src/Main.cpp src/AudioEngine.cpp src/SystemResources.cpp)
target_compile_definitions(BmsPlayerProfile PRIVATE BMS_PERF_DIAGNOSTICS)
target_link_libraries(BmsPlayerProfile PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)

add_executable(BmsRenderTests EXCLUDE_FROM_ALL tests/RenderTests.cpp src/AudioEngine.cpp src/SystemResources.cpp)
target_compile_definitions(BmsRenderTests PRIVATE BMS_PERF_DIAGNOSTICS)
target_link_libraries(BmsRenderTests PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)

add_executable(BmsCompatibilityTests tests/CompatibilityTests.cpp)
target_link_libraries(BmsCompatibilityTests PRIVATE bms_core gdiplus ole32 vfw32)
add_test(NAME BmsCompatibilityTests COMMAND BmsCompatibilityTests ${CMAKE_CURRENT_BINARY_DIR}/CompatibilitySamples)

add_executable(BmsCompatibilityPlaybackTests tests/CompatibilityPlaybackTests.cpp src/AudioEngine.cpp src/SystemResources.cpp)
target_link_libraries(BmsCompatibilityPlaybackTests PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh vfw32)
add_test(NAME BmsCompatibilityPlaybackTests COMMAND BmsCompatibilityPlaybackTests ${CMAKE_CURRENT_BINARY_DIR}/CompatibilitySamples)
set_tests_properties(BmsCompatibilityPlaybackTests PROPERTIES DEPENDS BmsCompatibilityTests RUN_SERIAL TRUE)

add_executable(BmsCoreTests tests/ParserTests.cpp)
target_link_libraries(BmsCoreTests PRIVATE bms_core)
add_test(NAME BmsCoreTests COMMAND BmsCoreTests)

add_executable(BmsLibraryTests tests/LibraryTests.cpp)
target_link_libraries(BmsLibraryTests PRIVATE bms_core bms_song_selection ole32)
add_test(NAME BmsLibraryTests COMMAND BmsLibraryTests --test ${CMAKE_CURRENT_BINARY_DIR} "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Songs/Soluthm Test")

add_executable(BmsPatternAnalysisTests tests/PatternAnalysisTests.cpp)
target_link_libraries(BmsPatternAnalysisTests PRIVATE bms_core)
add_test(NAME BmsPatternAnalysisTests COMMAND BmsPatternAnalysisTests)

add_executable(BmsAdaptiveRandomTests tests/AdaptiveRandomTests.cpp)
target_link_libraries(BmsAdaptiveRandomTests PRIVATE bms_core)
add_test(NAME BmsAdaptiveRandomTests COMMAND BmsAdaptiveRandomTests)

add_executable(BmsSongGroupingTests tests/SongGroupingTests.cpp)
target_link_libraries(BmsSongGroupingTests PRIVATE bms_core)
add_test(NAME BmsSongGroupingTests COMMAND BmsSongGroupingTests)

add_executable(BmsSongSelectionTests tests/SongSelectionTests.cpp)
target_link_libraries(BmsSongSelectionTests PRIVATE bms_song_selection)
add_test(NAME BmsSongSelectionTests COMMAND BmsSongSelectionTests)

add_executable(BmsAudioTests tests/AudioTests.cpp src/AudioEngine.cpp)
target_link_libraries(BmsAudioTests PRIVATE bms_core winmm mfplat mfreadwrite mfuuid ole32)

add_executable(BmsSourceAuditTests tests/SourceAuditTests.cpp src/AudioEngine.cpp)
target_link_libraries(BmsSourceAuditTests PRIVATE bms_core bms_song_selection winmm mfplat mfreadwrite mfuuid ole32)
add_test(NAME BmsSourceAuditTests COMMAND BmsSourceAuditTests)

add_executable(BmsSongCompatibilityTests EXCLUDE_FROM_ALL tests/SongCompatibilityTests.cpp src/AudioEngine.cpp)
target_link_libraries(BmsSongCompatibilityTests PRIVATE bms_core winmm mfplat mfreadwrite mfuuid ole32)

add_executable(BmsFrameTests tests/FrameTests.cpp)
target_include_directories(BmsFrameTests PRIVATE src)
target_link_libraries(BmsFrameTests PRIVATE winmm)
add_test(NAME BmsFrameTests COMMAND BmsFrameTests)

add_executable(BmsSystemSoundTests tests/SystemSoundTests.cpp)
target_include_directories(BmsSystemSoundTests PRIVATE src)
add_test(NAME BmsSystemSoundTests COMMAND BmsSystemSoundTests)

add_executable(BmsLatestEffectTests tests/LatestEffectTests.cpp)
target_include_directories(BmsLatestEffectTests PRIVATE src)
add_test(NAME BmsLatestEffectTests COMMAND BmsLatestEffectTests)

add_executable(BmsLongNoteTests tests/LongNoteTests.cpp)
target_include_directories(BmsLongNoteTests PRIVATE src)
add_test(NAME BmsLongNoteTests COMMAND BmsLongNoteTests)

add_executable(BmsJudgementTests tests/JudgementTests.cpp)
target_include_directories(BmsJudgementTests PRIVATE src)
add_test(NAME BmsJudgementTests COMMAND BmsJudgementTests)

add_executable(BmsPlayOutcomeTests tests/PlayOutcomeTests.cpp)
target_include_directories(BmsPlayOutcomeTests PRIVATE src)
add_test(NAME BmsPlayOutcomeTests COMMAND BmsPlayOutcomeTests)

add_executable(BmsReplayTests tests/ReplayTests.cpp)
target_link_libraries(BmsReplayTests PRIVATE bms_core)
add_test(NAME BmsReplayTests COMMAND BmsReplayTests "${CMAKE_BINARY_DIR}/Validation/Replay")

add_executable(BmsAutoPlayTests tests/AutoPlayTests.cpp)
target_include_directories(BmsAutoPlayTests PRIVATE src)
add_test(NAME BmsAutoPlayTests COMMAND BmsAutoPlayTests)

add_executable(BmsTimingCalibrationTests tests/TimingCalibrationTests.cpp)
target_include_directories(BmsTimingCalibrationTests PRIVATE src)
add_test(NAME BmsTimingCalibrationTests COMMAND BmsTimingCalibrationTests)

add_executable(BmsFeedbackTests tests/FeedbackTests.cpp)
target_include_directories(BmsFeedbackTests PRIVATE src)
add_test(NAME BmsFeedbackTests COMMAND BmsFeedbackTests ${CMAKE_SOURCE_DIR}/Validation/splash-preview.bmp)

add_executable(BmsGrooveGaugeTests tests/GrooveGaugeTests.cpp)
target_include_directories(BmsGrooveGaugeTests PRIVATE src)
add_test(NAME BmsGrooveGaugeTests COMMAND BmsGrooveGaugeTests)

add_executable(BmsResultScoreTests tests/ResultScoreTests.cpp)
target_include_directories(BmsResultScoreTests PRIVATE src)
add_test(NAME BmsResultScoreTests COMMAND BmsResultScoreTests)

add_executable(BmsPlayRecordStoreTests tests/PlayRecordStoreTests.cpp)
target_include_directories(BmsPlayRecordStoreTests PRIVATE src)
add_test(NAME BmsPlayRecordStoreTests COMMAND BmsPlayRecordStoreTests ${CMAKE_CURRENT_BINARY_DIR}/Validation/PlayRecordStore)

add_executable(BmsPracticeTests tests/PracticeTests.cpp)
target_include_directories(BmsPracticeTests PRIVATE src)
add_test(NAME BmsPracticeTests COMMAND BmsPracticeTests)

add_executable(BmsKeyBeamTests tests/KeyBeamTests.cpp)
target_include_directories(BmsKeyBeamTests PRIVATE src)
add_test(NAME BmsKeyBeamTests COMMAND BmsKeyBeamTests ${CMAKE_SOURCE_DIR}/Validation/key-beam-preview.bmp)

add_executable(BmsDisplayTests tests/DisplayTests.cpp src/AudioEngine.cpp src/SystemResources.cpp)
target_link_libraries(BmsDisplayTests PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
add_test(NAME BmsDisplayTests COMMAND BmsDisplayTests ${CMAKE_SOURCE_DIR}/Validation)

# Phase 0 records existing native settings behavior; it does not enable a new UI.
add_executable(BmsSettingsPhase0Tests tests/SettingsPhase0Tests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
target_link_libraries(BmsSettingsPhase0Tests PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
add_test(NAME BmsSettingsPhase0Tests COMMAND BmsSettingsPhase0Tests
    "${CMAKE_SOURCE_DIR}/tests/fixtures/SettingsPhase0.ini" "${CMAKE_BINARY_DIR}/Validation/SettingsPhase0")
set_tests_properties(BmsSettingsPhase0Tests PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)
add_executable(BmsProfileUpdateTests tests/ProfileUpdateTests.cpp)
target_include_directories(BmsProfileUpdateTests PRIVATE src)
add_test(NAME BmsProfileUpdateTests COMMAND BmsProfileUpdateTests)

add_executable(BmsSettingsControllerTests tests/SettingsControllerTests.cpp)
add_test(NAME BmsSettingsControllerTests COMMAND BmsSettingsControllerTests)

add_executable(BmsBgaTests tests/BgaTests.cpp)
target_link_libraries(BmsBgaTests PRIVATE bms_core gdiplus ole32)
add_test(NAME BmsBgaTests COMMAND BmsBgaTests ${CMAKE_SOURCE_DIR}/Validation/BgaTests)

add_executable(BmsVideoFrameScalerTests tests/VideoFrameScalerTests.cpp)
target_include_directories(BmsVideoFrameScalerTests PRIVATE src)
add_test(NAME BmsVideoFrameScalerTests COMMAND BmsVideoFrameScalerTests)

add_executable(BmsVideoTests tests/VideoBgaTests.cpp)
target_compile_definitions(BmsVideoTests PRIVATE BMS_VIDEO_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/video")
target_link_libraries(BmsVideoTests PRIVATE bms_core mfplat mfreadwrite mfuuid ole32 gdiplus vfw32 d3d11)
add_test(NAME BmsVideoTests COMMAND BmsVideoTests ${CMAKE_CURRENT_BINARY_DIR}/Validation/VideoTests)

add_executable(BmsUiTests tests/UiTests.cpp)
target_link_libraries(BmsUiTests PRIVATE comctl32)
add_dependencies(BmsUiTests BmsPlayer)
add_test(NAME BmsUiTests COMMAND BmsUiTests $<TARGET_FILE:BmsPlayer> ${CMAKE_SOURCE_DIR}/Validation)

add_custom_command(TARGET BmsPlayer POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:BmsPlayer>/Assets
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:BmsPlayer>/Assets/Licenses
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/third_party/fsr1/LICENSE" "$<TARGET_FILE_DIR:BmsPlayer>/Assets/Licenses/FSR1-LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/docs/licenses/Zlib.txt $<TARGET_FILE_DIR:BmsPlayer>/Assets/Licenses/Zlib.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/third_party/lua/LICENSE.txt $<TARGET_FILE_DIR:BmsPlayer>/Assets/Licenses/Lua.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/third_party/asio/LICENSE.txt $<TARGET_FILE_DIR:BmsPlayer>/Assets/Licenses/ASIO-SDK.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/third_party/signalsmith-stretch/LICENSE.txt $<TARGET_FILE_DIR:BmsPlayer>/Assets/Licenses/Signalsmith-Stretch.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/third_party/signalsmith-stretch/signalsmith-linear/LICENSE.txt $<TARGET_FILE_DIR:BmsPlayer>/Assets/Licenses/Signalsmith-Linear.txt
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_SOURCE_DIR}/third_party/nvapi/License.txt $<TARGET_FILE_DIR:BmsPlayer>/Assets/Licenses/NVIDIA-NVAPI.txt)

add_executable(BmsPerformanceExperiment EXCLUDE_FROM_ALL tests/PerformanceExperiment.cpp)
target_link_libraries(BmsPerformanceExperiment PRIVATE bms_core)
add_executable(BmsGameplayProfile EXCLUDE_FROM_ALL tests/GameplayProfile.cpp src/AudioEngine.cpp src/SystemResources.cpp)
target_compile_definitions(BmsGameplayProfile PRIVATE BMS_PERF_DIAGNOSTICS BMS_FRAME_DIAGNOSTICS)
target_link_libraries(BmsGameplayProfile PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
add_dependencies(BmsGameplayProfile BmsPlayer)
add_executable(BmsOutputCadenceProfile EXCLUDE_FROM_ALL tests/OutputCadenceProfile.cpp)
target_include_directories(BmsOutputCadenceProfile PRIVATE src)
target_link_libraries(BmsOutputCadenceProfile PRIVATE d3d11 dxgi dcomp d2d1 winmm ole32)
add_executable(BmsFrameStudyRasterTests tests/FrameStudyRasterTests.cpp src/app.rc)
add_test(NAME BmsFrameStudyRasterTests COMMAND BmsFrameStudyRasterTests)

# Diagnostic executables use the same embedded gameplay font as the shipped game.
foreach(hud_font_target BmsDisplayTests BmsGameplayProfile BmsPlayerProfile BmsRenderTests)
    target_sources(${hud_font_target} PRIVATE src/app.rc)
endforeach()
set_property(SOURCE src/app.rc APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Fonts/Michroma-Regular.ttf")

# Rust parser helpers remain opt-in. The song-selection model defaults to Rust
# outside Debug, and its C++ implementation remains available as a fallback.
include(cmake/RustBackend.cmake)

foreach(song_ui_target BmsPlayer BmsPlayerTest BmsPlayerProfile BmsDiagnosticsTests BmsRenderTests BmsCompatibilityPlaybackTests BmsDisplayTests BmsGameplayProfile BmsSettingsPhase0Tests)
    bms_attach_song_list_ui(${song_ui_target})
endforeach()

add_executable(BmsKeyModeFilterTests tests/KeyModeFilterTests.cpp)
target_link_libraries(BmsKeyModeFilterTests PRIVATE bms_core)
add_test(NAME BmsKeyModeFilterTests COMMAND BmsKeyModeFilterTests)

add_executable(BmsDifficultyTableTests tests/DifficultyTableTests.cpp)
target_link_libraries(BmsDifficultyTableTests PRIVATE bms_core)
add_test(NAME BmsDifficultyTableTests COMMAND BmsDifficultyTableTests "${CMAKE_CURRENT_BINARY_DIR}/Validation/DifficultyTable")

add_executable(BmsCourseTests tests/CourseTests.cpp)
target_link_libraries(BmsCourseTests PRIVATE bms_core)
add_test(NAME BmsCourseTests COMMAND BmsCourseTests)

add_executable(BmsFavoritesTests tests/FavoritesTests.cpp)
target_link_libraries(BmsFavoritesTests PRIVATE bms_core)
add_test(NAME BmsFavoritesTests COMMAND BmsFavoritesTests)

add_executable(BmsSongMemoTests tests/SongMemoTests.cpp)
target_link_libraries(BmsSongMemoTests PRIVATE bms_core)
add_test(NAME BmsSongMemoTests COMMAND BmsSongMemoTests)

add_executable(BmsKeyModeLaneTests tests/KeyModeLaneTests.cpp)
target_link_libraries(BmsKeyModeLaneTests PRIVATE bms_core)
add_test(NAME BmsKeyModeLaneTests COMMAND BmsKeyModeLaneTests)

add_executable(BmsLogicalInputTests tests/LogicalInputTests.cpp)
add_test(NAME BmsLogicalInputTests COMMAND BmsLogicalInputTests)

add_executable(SoluthmSkinBindingTests tests/SkinBindingTests.cpp src/AudioEngine.cpp src/SystemResources.cpp)
target_compile_definitions(SoluthmSkinBindingTests PRIVATE BMS_ENABLE_SKIN_BINDINGS)
target_link_libraries(SoluthmSkinBindingTests PRIVATE soluthm_skin_render bms_core bms_song_selection
    comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh d3d11 d2d1 windowscodecs)
bms_attach_song_list_ui(SoluthmSkinBindingTests)
add_test(NAME SoluthmSkinBindingTests COMMAND SoluthmSkinBindingTests
    "${CMAKE_SOURCE_DIR}/tests/fixtures/skins/data-binding.semaskin" "${CMAKE_BINARY_DIR}/Validation/SkinBinding")
set_tests_properties(SoluthmSkinBindingTests PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)

add_executable(SoluthmSkinApplicationTests tests/SkinApplicationTests.cpp src/AudioEngine.cpp src/SystemResources.cpp)
target_compile_definitions(SoluthmSkinApplicationTests PRIVATE BMS_ENABLE_SKIN_BINDINGS)
target_link_libraries(SoluthmSkinApplicationTests PRIVATE soluthm_skin_render bms_core bms_song_selection
    comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh d3d11 d2d1 windowscodecs)
bms_attach_song_list_ui(SoluthmSkinApplicationTests)
add_test(NAME SoluthmSkinApplicationTests COMMAND SoluthmSkinApplicationTests
    "${CMAKE_SOURCE_DIR}/tests/fixtures/skins" "${CMAKE_BINARY_DIR}/Validation/SkinApplication")
set_tests_properties(SoluthmSkinApplicationTests PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)
add_test(NAME SoluthmNoteImageTests COMMAND SoluthmSkinApplicationTests
    "${CMAKE_SOURCE_DIR}/tests/fixtures/skins" "${CMAKE_BINARY_DIR}/Validation/NoteImages" --note-images)
set_tests_properties(SoluthmNoteImageTests PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)

if(BMS_ENABLE_RMLUI AND BMS_ENABLE_RMLUI_SONG_LIST)
    add_executable(BmsRmlSongListTests tests/RmlSongListTests.cpp)
    target_link_libraries(BmsRmlSongListTests PRIVATE gdiplus)
    bms_attach_song_list_ui(BmsRmlSongListTests)
    add_test(NAME BmsRmlSongListTests COMMAND BmsRmlSongListTests "${CMAKE_BINARY_DIR}/Validation/RmlUi")

    add_executable(BmsRmlSongListHostTests tests/RmlSongListHostTests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
    target_link_libraries(BmsRmlSongListHostTests PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
    bms_attach_song_list_ui(BmsRmlSongListHostTests)
    add_test(NAME BmsRmlSongListHostTests COMMAND BmsRmlSongListHostTests "${CMAKE_BINARY_DIR}/Validation/RmlUi")
    set_tests_properties(BmsRmlSongListTests BmsRmlSongListHostTests PROPERTIES TIMEOUT 30)
endif()

if(BMS_ENABLE_RMLUI AND BMS_ENABLE_RMLUI_SETTINGS)
    add_executable(BmsSongLibraryUiTests tests/SongLibraryUiTests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
    target_link_libraries(BmsSongLibraryUiTests PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
    bms_attach_song_list_ui(BmsSongLibraryUiTests)
    add_test(NAME BmsSongLibraryUiTests COMMAND BmsSongLibraryUiTests "${CMAKE_BINARY_DIR}/Validation/SongLibrary2UI")
    set_tests_properties(BmsSongLibraryUiTests PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_executable(BmsSettingsPhase3Tests tests/SettingsPhase3Tests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
    target_link_libraries(BmsSettingsPhase3Tests PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
    bms_attach_song_list_ui(BmsSettingsPhase3Tests)
    add_test(NAME BmsSettingsPhase3Tests COMMAND BmsSettingsPhase3Tests "${CMAKE_SOURCE_DIR}/tests/fixtures/SettingsPhase0.ini" "${CMAKE_BINARY_DIR}/Validation/SettingsPhase3")
    set_tests_properties(BmsSettingsPhase3Tests PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)
    add_executable(BmsSettingsPhase5Tests tests/SettingsPhase5Tests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
    target_link_libraries(BmsSettingsPhase5Tests PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
    bms_attach_song_list_ui(BmsSettingsPhase5Tests)
    add_test(NAME BmsSettingsPhase5Tests COMMAND BmsSettingsPhase5Tests "${CMAKE_SOURCE_DIR}/tests/fixtures/SettingsPhase0.ini" "${CMAKE_BINARY_DIR}/Validation/SettingsPhase5")
    set_tests_properties(BmsSettingsPhase5Tests PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_executable(BmsSettingsPhase6Tests tests/SettingsPhase6Tests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
    target_link_libraries(BmsSettingsPhase6Tests PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
    bms_attach_song_list_ui(BmsSettingsPhase6Tests)
    add_test(NAME BmsSettingsPhase6Tests COMMAND BmsSettingsPhase6Tests "${CMAKE_SOURCE_DIR}/tests/fixtures/SettingsPhase0.ini" "${CMAKE_BINARY_DIR}/Validation/SettingsPhase6")
    set_tests_properties(BmsSettingsPhase6Tests PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    add_executable(SoluthmLr2SkinSettingsTests tests/Lr2SkinSettingsTests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
    target_compile_definitions(SoluthmLr2SkinSettingsTests PRIVATE BMS_ENABLE_SKIN_BINDINGS)
    target_link_libraries(SoluthmLr2SkinSettingsTests PRIVATE soluthm_skin_render bms_core bms_song_selection
        comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh d3d11 d2d1 windowscodecs)
    bms_attach_song_list_ui(SoluthmLr2SkinSettingsTests)
    add_test(NAME SoluthmLr2SkinSettingsTests COMMAND SoluthmLr2SkinSettingsTests "${CMAKE_SOURCE_DIR}/tests/fixtures/SettingsPhase0.ini" "${CMAKE_BINARY_DIR}/Validation/Lr2SkinSettings")
    set_tests_properties(SoluthmLr2SkinSettingsTests PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    add_executable(SoluthmLr2TransitionTests tests/Lr2TransitionTests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
    target_compile_definitions(SoluthmLr2TransitionTests PRIVATE BMS_ENABLE_SKIN_BINDINGS)
    target_link_libraries(SoluthmLr2TransitionTests PRIVATE soluthm_skin_render bms_core bms_song_selection
        comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh d3d11 d2d1 windowscodecs)
    bms_attach_song_list_ui(SoluthmLr2TransitionTests)
    add_test(NAME SoluthmLr2TransitionTests COMMAND SoluthmLr2TransitionTests "${CMAKE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/Validation/Lr2Transition")
    set_tests_properties(SoluthmLr2TransitionTests PROPERTIES TIMEOUT 240 RUN_SERIAL TRUE)
    add_executable(BmsRmlSettingsHostTests tests/RmlSettingsHostTests.cpp)
    target_link_libraries(BmsRmlSettingsHostTests PRIVATE gdiplus)
    bms_attach_song_list_ui(BmsRmlSettingsHostTests)
    add_test(NAME BmsRmlSettingsHostTests COMMAND BmsRmlSettingsHostTests
        "$<TARGET_FILE_DIR:BmsRmlSettingsHostTests>/Assets/UI/settings-probe.rml" "${CMAKE_BINARY_DIR}/Validation/RmlSettings")
    set_tests_properties(BmsRmlSettingsHostTests PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)
endif()

bms_finalize_performance()

add_executable(BmsAccuracyRestartTests tests/AccuracyRestartTests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
target_link_libraries(BmsAccuracyRestartTests PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
bms_attach_song_list_ui(BmsAccuracyRestartTests)
add_test(NAME BmsAccuracyRestartTests COMMAND BmsAccuracyRestartTests "${CMAKE_BINARY_DIR}/Validation/AccuracyRestart")
set_tests_properties(BmsAccuracyRestartTests PROPERTIES TIMEOUT 45 RUN_SERIAL TRUE)

add_executable(BmsReplayPlaybackTests tests/ReplayPlaybackTests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
target_compile_definitions(BmsReplayPlaybackTests PRIVATE BMS_ENABLE_SKIN_BINDINGS)
target_link_libraries(BmsReplayPlaybackTests PRIVATE soluthm_skin_render bms_core bms_song_selection
    comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh d3d11 d2d1 windowscodecs)
bms_attach_song_list_ui(BmsReplayPlaybackTests)
add_test(NAME BmsReplayPlaybackTests COMMAND BmsReplayPlaybackTests "${CMAKE_BINARY_DIR}/Validation/ReplayPlayback")
set_tests_properties(BmsReplayPlaybackTests PROPERTIES TIMEOUT 150 RUN_SERIAL TRUE)
add_test(NAME BmsReplayApplicationTests COMMAND BmsReplayPlaybackTests "${CMAKE_BINARY_DIR}/Validation/ReplayApplication" --app)
set_tests_properties(BmsReplayApplicationTests PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)

add_executable(BmsControllerTests tests/ControllerTests.cpp)
target_link_libraries(BmsControllerTests PRIVATE ole32 comctl32)
add_test(NAME BmsControllerTests COMMAND BmsControllerTests "${CMAKE_BINARY_DIR}/Validation/Controller")
set_tests_properties(BmsControllerTests PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)

add_executable(SoluthmIRChartCatalog tools/ir/cloudflare/ChartCatalog.cpp)
set_target_properties(SoluthmIRChartCatalog PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/Tools")
target_link_libraries(SoluthmIRChartCatalog PRIVATE bms_core)

add_executable(SoluthmSkinEditor WIN32 src/editor/SkinEditor.cpp)
add_custom_command(TARGET SoluthmSkinEditor POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:SoluthmSkinEditor>/Assets/Fonts"
 COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Fonts" "$<TARGET_FILE_DIR:SoluthmSkinEditor>/Assets/Fonts")
set_target_properties(SoluthmSkinEditor PROPERTIES
    OUTPUT_NAME "Soluthm Skin Editor"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/Tools")
target_link_libraries(SoluthmSkinEditor PRIVATE soluthm_skin_render comdlg32 comctl32 d2d1 ole32)
target_link_libraries(SoluthmSkinEditor PRIVATE shell32)
add_test(NAME SoluthmSkinEditorSmoke COMMAND SoluthmSkinEditor --smoke)
set_tests_properties(SoluthmSkinEditorSmoke PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" TIMEOUT 30 RUN_SERIAL TRUE)
add_executable(SoluthmSkinAnimationTests tests/SkinAnimationTests.cpp)
target_link_libraries(SoluthmSkinAnimationTests PRIVATE soluthm_skin)
add_test(NAME SoluthmSkinAnimationTests COMMAND SoluthmSkinAnimationTests)
add_executable(SoluthmAnimationEditModelTests tests/AnimationEditModelTests.cpp)
target_link_libraries(SoluthmAnimationEditModelTests PRIVATE soluthm_skin windowscodecs ole32)
add_test(NAME SoluthmAnimationEditModelTests COMMAND SoluthmAnimationEditModelTests)
add_executable(SoluthmAnimationEditorDialogTests tests/AnimationEditorDialogTests.cpp)
target_link_libraries(SoluthmAnimationEditorDialogTests PRIVATE soluthm_skin windowscodecs ole32 comdlg32)
add_test(NAME SoluthmAnimationEditorDialogTests COMMAND SoluthmAnimationEditorDialogTests)
foreach(default_skin_target BmsPlayer SoluthmSkinApplicationTests SoluthmSkinEditor)
 # Run even when the executable is already up to date: skin-only edits must ship.
 add_custom_target(${default_skin_target}DefaultSkinAssets
 COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${default_skin_target}>/Assets/Skins/DefaultSkin"
 COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/Assets/Skins/DefaultSkin" "$<TARGET_FILE_DIR:${default_skin_target}>/Assets/Skins/DefaultSkin"
 DEPENDS "${CMAKE_SOURCE_DIR}/Assets/Skins/DefaultSkin/DefaultReference.semaskin"
 VERBATIM)
 add_dependencies(${default_skin_target} ${default_skin_target}DefaultSkinAssets)
endforeach()

# The bundled LR2 skin (tools/GenerateLr2DefaultSkin.py). First-run setup prefers it for the slots it covers.
set(bundled_lr2_skin "${CMAKE_SOURCE_DIR}/Assets/Skins/Lr2Default")
add_custom_target(BmsPlayerLr2DefaultSkin
 COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:BmsPlayer>/Assets/Skins/Lr2Default"
 COMMAND ${CMAKE_COMMAND} -E copy_directory "${bundled_lr2_skin}" "$<TARGET_FILE_DIR:BmsPlayer>/Assets/Skins/Lr2Default"
 DEPENDS "${bundled_lr2_skin}/Play/play_7.lr2skin"
 VERBATIM)
add_dependencies(BmsPlayer BmsPlayerLr2DefaultSkin)
# Meridian is the default beatoraja skin for select, 7KEY play, decide and result; Package.ps1 ships it.
add_custom_target(BmsPlayerMeridianSkin
 COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:BmsPlayer>/Assets/Skins/Meridian"
 COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/Assets/Skins/Meridian" "$<TARGET_FILE_DIR:BmsPlayer>/Assets/Skins/Meridian"
 DEPENDS "${CMAKE_SOURCE_DIR}/Assets/Skins/Meridian/select.json"
         "${CMAKE_SOURCE_DIR}/Assets/Skins/Meridian/play7.json"
         "${CMAKE_SOURCE_DIR}/Assets/Skins/Meridian/decide.json"
         "${CMAKE_SOURCE_DIR}/Assets/Skins/Meridian/result.json"
 VERBATIM)
add_dependencies(BmsPlayer BmsPlayerMeridianSkin)
# The bundled test songs (tools/GenerateTestSongs.py), registered in the song library on the first start.
set(bundled_test_songs "${CMAKE_SOURCE_DIR}/Assets/Songs/Soluthm Test")
add_custom_target(BmsPlayerTestSongs
 COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:BmsPlayer>/Assets/Songs/Soluthm Test"
 COMMAND ${CMAKE_COMMAND} -E copy_directory "${bundled_test_songs}" "$<TARGET_FILE_DIR:BmsPlayer>/Assets/Songs/Soluthm Test"
 VERBATIM)
add_dependencies(BmsPlayer BmsPlayerTestSongs)
add_test(NAME SoluthmLr2DefaultPlayTests COMMAND SoluthmLr2PreviewTests
 --real-play "${bundled_lr2_skin}/Play/play_7.lr2skin")
add_test(NAME SoluthmLr2DefaultPlayDiagnostics COMMAND SoluthmLr2PreviewTests
 --report "${bundled_lr2_skin}/Play/play_7.lr2skin")
set_tests_properties(SoluthmLr2DefaultPlayDiagnostics PROPERTIES
 PASS_REGULAR_EXPRESSION "loaded: [1-9][0-9]* textures, [1-9][0-9]* layers, 0 diagnostics")

add_custom_command(TARGET BmsPlayer POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:BmsPlayer>/Assets/Licenses"
 COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/third_party/pl_mpeg/NOTICE.txt" "$<TARGET_FILE_DIR:BmsPlayer>/Assets/Licenses/PL_MPEG.txt")
add_custom_command(TARGET BmsPlayer POST_BUILD
 COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:BmsPlayer>/Assets/UI"
 COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/Assets/UI/song-list.rml" "${CMAKE_SOURCE_DIR}/Assets/UI/song-list.rcss" "$<TARGET_FILE_DIR:BmsPlayer>/Assets/UI")

# Every standalone skin renderer uses the same built-in font faces as the game.
foreach(font_target SoluthmSkinRenderTests SoluthmTextAnimationRenderTests SoluthmSkinBindingTests SoluthmSkinApplicationTests SoluthmSkinEditor)
 target_sources(${font_target} PRIVATE src/app.rc)
endforeach()
set_property(SOURCE src/app.rc APPEND PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Fonts/Oxanium-Regular.ttf" "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Fonts/Oxanium-Bold.ttf")
# Opt-in real-application memory transition diagnostic. Keep settings/assets isolated.
add_executable(BmsMemoryTransitionTests EXCLUDE_FROM_ALL tests/MemoryTransitionTests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
set_target_properties(BmsMemoryTransitionTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/MemoryTransition")
target_compile_definitions(BmsMemoryTransitionTests PRIVATE BMS_ENABLE_SKIN_BINDINGS)
target_link_libraries(BmsMemoryTransitionTests PRIVATE bms_core bms_song_selection soluthm_skin_render comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
bms_attach_song_list_ui(BmsMemoryTransitionTests)
add_custom_command(TARGET BmsMemoryTransitionTests POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/Assets" "$<TARGET_FILE_DIR:BmsMemoryTransitionTests>/Assets")

add_executable(SoluthmSkinHudImageTests tests/SkinHudImageTests.cpp src/app.rc)
target_link_libraries(SoluthmSkinHudImageTests PRIVATE soluthm_skin_render d3d11 d2d1 windowscodecs ole32 comdlg32 psapi)
add_test(NAME SoluthmSkinHudImageTests COMMAND SoluthmSkinHudImageTests "${CMAKE_SOURCE_DIR}/tests/fixtures/skins/hud-images.semaskin" "${CMAKE_BINARY_DIR}/Validation/SkinHudImages")
set_tests_properties(SoluthmSkinHudImageTests PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)

add_executable(SoluthmDefaultHudImageTests tests/DefaultHudImageTests.cpp src/app.rc)
target_link_libraries(SoluthmDefaultHudImageTests PRIVATE soluthm_skin_render d3d11 d2d1 windowscodecs ole32 comdlg32)
add_test(NAME SoluthmDefaultHudImageTests COMMAND SoluthmDefaultHudImageTests "${CMAKE_SOURCE_DIR}/Assets/Skins/DefaultReference.semaskin" "${CMAKE_BINARY_DIR}/Validation/DefaultHudImages")
set_tests_properties(SoluthmDefaultHudImageTests PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)

# Isolated diagnostic build: probes never run in the default player.
add_library(soluthm_skin_render_hud_probe STATIC EXCLUDE_FROM_ALL src/skin/SkinRenderer.cpp src/skin/SkinApplication.cpp)
target_compile_definitions(soluthm_skin_render_hud_probe PRIVATE BMS_HUD_FRAME_PROBE)
target_link_libraries(soluthm_skin_render_hud_probe PUBLIC soluthm_skin PRIVATE soluthm_skin_inflate d3d11 d2d1 msimg32 windowscodecs ole32 gdi32 user32)
add_executable(BmsHudFrameProfile EXCLUDE_FROM_ALL tests/HudFrameProfile.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
set_target_properties(BmsHudFrameProfile PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/HudProbe")
target_compile_definitions(BmsHudFrameProfile PRIVATE BMS_ENABLE_SKIN_BINDINGS BMS_HUD_FRAME_PROBE)
target_link_libraries(BmsHudFrameProfile PRIVATE soluthm_skin_render_hud_probe bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
bms_attach_song_list_ui(BmsHudFrameProfile)
add_custom_command(TARGET BmsHudFrameProfile POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/Assets" "$<TARGET_FILE_DIR:BmsHudFrameProfile>/Assets")


# Launcher shares the existing native engine's configuration and metadata cache.
add_executable(SoluthmLauncher WIN32 src/Launcher.cpp src/app.rc)
target_link_libraries(SoluthmLauncher PRIVATE bms_core comctl32 shell32 ole32)
set_target_properties(BmsPlayer PROPERTIES OUTPUT_NAME "Soluthm")
add_dependencies(BmsPlayer SoluthmLauncher)
add_executable(SoluthmLauncherTests tests/LauncherTests.cpp)
target_link_libraries(SoluthmLauncherTests PRIVATE bms_core)
add_test(NAME SoluthmLauncherTests COMMAND SoluthmLauncherTests "${CMAKE_BINARY_DIR}/Validation/Launcher")

add_executable(SoluthmLauncherUiTests tests/LauncherUiTests.cpp)
target_link_libraries(SoluthmLauncherUiTests PRIVATE bms_core comctl32 shell32 ole32 gdiplus)
add_dependencies(SoluthmLauncherUiTests BmsPlayer)
add_test(NAME SoluthmLauncherUiTests COMMAND SoluthmLauncherUiTests "${CMAKE_BINARY_DIR}/Validation/LauncherUI" "$<TARGET_FILE_DIR:BmsPlayer>")
set_tests_properties(SoluthmLauncherUiTests PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
add_executable(SoluthmStartupIntegrationTests tests/StartupSettingsIntegrationTests.cpp src/AudioEngine.cpp src/SystemResources.cpp src/app.rc)
target_link_libraries(SoluthmStartupIntegrationTests PRIVATE bms_core bms_song_selection comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh)
bms_attach_song_list_ui(SoluthmStartupIntegrationTests)
add_test(NAME SoluthmStartupIntegrationTests COMMAND SoluthmStartupIntegrationTests "${CMAKE_BINARY_DIR}/Validation/LauncherEngine")

# Optional user-provided navigation sound; missing assets never fail the build.
add_custom_command(TARGET BmsPlayer POST_BUILD
    COMMAND ${CMAKE_COMMAND} "-DSOURCE=${CMAKE_SOURCE_DIR}/Assets/songlistscroll.mp3" "-DDEST=$<TARGET_FILE_DIR:BmsPlayer>/Assets/songlistscroll.mp3" -P "${CMAKE_SOURCE_DIR}/cmake/CopyOptionalAsset.cmake")

add_executable(SoluthmOfficialJudgementTests tests/OfficialJudgementTests.cpp)
target_include_directories(SoluthmOfficialJudgementTests PRIVATE src)
add_test(NAME SoluthmOfficialJudgementTests COMMAND SoluthmOfficialJudgementTests)
add_executable(SoluthmOfficialJudgementIntegrationTests tests/OfficialJudgementIntegrationTests.cpp src/AudioEngine.cpp src/SystemResources.cpp)
target_compile_definitions(SoluthmOfficialJudgementIntegrationTests PRIVATE BMS_ENABLE_SKIN_BINDINGS)
target_link_libraries(SoluthmOfficialJudgementIntegrationTests PRIVATE soluthm_skin_render bms_core bms_song_selection
    comctl32 comdlg32 shell32 shlwapi winmm mfplat mfreadwrite mfuuid ole32 gdiplus psapi pdh d3d11 d2d1 windowscodecs)
bms_attach_song_list_ui(SoluthmOfficialJudgementIntegrationTests)
add_test(NAME SoluthmOfficialJudgementIntegrationTests COMMAND SoluthmOfficialJudgementIntegrationTests "${CMAKE_BINARY_DIR}/Validation/OfficialJudge")
set_tests_properties(SoluthmOfficialJudgementIntegrationTests PROPERTIES TIMEOUT 120 RUN_SERIAL TRUE)

target_link_libraries(SoluthmLauncher PRIVATE soluthm_skin gdiplus)

target_link_libraries(SoluthmLauncherUiTests PRIVATE soluthm_skin)

foreach(selection_asset decide.mp3 select.mp3)
 add_custom_command(TARGET BmsPlayer POST_BUILD COMMAND ${CMAKE_COMMAND} "-DSOURCE=${CMAKE_SOURCE_DIR}/Assets/${selection_asset}" "-DDEST=$<TARGET_FILE_DIR:BmsPlayer>/Assets/${selection_asset}" -P "${CMAKE_SOURCE_DIR}/cmake/CopyOptionalAsset.cmake")
endforeach()

# 에셋은 실행 파일 옆에서 찾으므로 Test/Assets, Test/Materials 는 상위 폴더로의 junction 으로 연결한다.
if(WIN32)
    foreach(bms_config Release Debug)
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/${bms_config}/Test")
        foreach(bms_link Assets Materials)
            if(NOT EXISTS "${CMAKE_BINARY_DIR}/${bms_config}/Test/${bms_link}")
                file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/${bms_config}/${bms_link}")
                file(TO_NATIVE_PATH "${CMAKE_BINARY_DIR}/${bms_config}/Test/${bms_link}" bms_link_path)
                file(TO_NATIVE_PATH "${CMAKE_BINARY_DIR}/${bms_config}/${bms_link}" bms_link_target)
                execute_process(COMMAND cmd /c mklink /J "${bms_link_path}" "${bms_link_target}" OUTPUT_QUIET ERROR_QUIET)
            endif()
        endforeach()
    endforeach()
endif()

add_executable(SoluthmGaugeCompatibilityTests tests/GaugeCompatibilityTests.cpp)
target_include_directories(SoluthmGaugeCompatibilityTests PRIVATE src)
add_test(NAME SoluthmGaugeCompatibilityTests COMMAND SoluthmGaugeCompatibilityTests)

add_executable(SoluthmIndependentGaugeTests tests/IndependentGaugeTests.cpp)
target_include_directories(SoluthmIndependentGaugeTests PRIVATE src)
add_test(NAME SoluthmIndependentGaugeTests COMMAND SoluthmIndependentGaugeTests)
add_executable(SoluthmIndependentGaugeShiftTests tests/IndependentGaugeShiftTests.cpp)
target_include_directories(SoluthmIndependentGaugeShiftTests PRIVATE src)
add_test(NAME SoluthmIndependentGaugeShiftTests COMMAND SoluthmIndependentGaugeShiftTests)
add_executable(SoluthmIndependentGaugeOracleTests tests/IndependentGaugeOracleTests.cpp)
target_include_directories(SoluthmIndependentGaugeOracleTests PRIVATE src)
add_test(NAME SoluthmIndependentGaugeOracleTests COMMAND SoluthmIndependentGaugeOracleTests
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/beatoraja-gauge-4307353.csv)
add_test(NAME SoluthmLR2orajaGaugeOracleTests COMMAND SoluthmIndependentGaugeOracleTests
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/lr2oraja-gauge-c1c8e4e.csv)

include(cmake/Installer.cmake)

# 테스트/프로파일링 실행 파일은 배포 실행 파일과 섞이지 않도록 <config>/Test에 둔다.
get_property(bms_all_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(bms_target IN LISTS bms_all_targets)
    get_target_property(bms_target_type ${bms_target} TYPE)
    if(bms_target_type STREQUAL "EXECUTABLE" AND bms_target MATCHES "(Tests?|Profile|Experiment)$")
        set_target_properties(${bms_target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/Test")
    endif()
endforeach()
