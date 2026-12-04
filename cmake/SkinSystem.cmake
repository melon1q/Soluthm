# Reuse the zlib sources already supplied by FreeType; do not link its UI runtime.
enable_language(C)
set(skin_zlib_dir "${PROJECT_SOURCE_DIR}/third_party/freetype/src/gzip")
if(NOT EXISTS "${skin_zlib_dir}/inflate.c")
    message(FATAL_ERROR "Skin ZIP support needs the existing FreeType submodule (git submodule update --init --recursive).")
endif()
add_library(soluthm_skin_inflate STATIC "${PROJECT_SOURCE_DIR}/src/skin/SkinInflate.c")
target_include_directories(soluthm_skin_inflate PUBLIC "${skin_zlib_dir}")
target_compile_definitions(soluthm_skin_inflate PUBLIC Z_PREFIX)

# Compile Lua in C++ exception mode so protected Lua calls unwind host objects.
set(skin_lua_dir "${PROJECT_SOURCE_DIR}/third_party/lua/src")
set(skin_lua_sources
    lapi.c lauxlib.c lbaselib.c lcode.c lctype.c ldebug.c ldo.c ldump.c lfunc.c lgc.c
    llex.c lmathlib.c lmem.c lobject.c lopcodes.c lparser.c lstate.c lstring.c lstrlib.c
    ltable.c ltablib.c ltm.c lundump.c lutf8lib.c lvm.c lzio.c)
list(TRANSFORM skin_lua_sources PREPEND "${skin_lua_dir}/")
set_source_files_properties(${skin_lua_sources} PROPERTIES LANGUAGE CXX)
add_library(soluthm_skin_lua STATIC ${skin_lua_sources})
target_include_directories(soluthm_skin_lua PUBLIC "${skin_lua_dir}")

add_library(soluthm_skin STATIC
    "${PROJECT_SOURCE_DIR}/src/skin/SkinZip.cpp"
    "${PROJECT_SOURCE_DIR}/src/skin/SkinJson.cpp"
    "${PROJECT_SOURCE_DIR}/src/skin/SkinImage.cpp"
    "${PROJECT_SOURCE_DIR}/src/skin/SkinLoader.cpp"
    "${PROJECT_SOURCE_DIR}/src/skin/SkinManager.cpp"
    "${PROJECT_SOURCE_DIR}/src/skin/lr2/Lr2Parser.cpp"
    "${PROJECT_SOURCE_DIR}/src/skin/beatoraja/BeatorajaSkin.cpp")
target_sources(soluthm_skin PRIVATE
    "${PROJECT_SOURCE_DIR}/src/skin/SkinData.cpp"
    "${PROJECT_SOURCE_DIR}/src/skin/beatoraja/LuaExecution.cpp")
target_include_directories(soluthm_skin PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(soluthm_skin PRIVATE soluthm_skin_inflate soluthm_skin_lua windowscodecs ole32)
add_executable(SoluthmSkinTests "${PROJECT_SOURCE_DIR}/tests/SkinTests.cpp")
target_link_libraries(SoluthmSkinTests PRIVATE soluthm_skin)
add_test(NAME SoluthmSkinTests COMMAND SoluthmSkinTests "${CMAKE_BINARY_DIR}/Validation/Skins" "${PROJECT_SOURCE_DIR}/tests/fixtures/skins/loader-result.semaskin")
set_tests_properties(SoluthmSkinTests PROPERTIES TIMEOUT 60)
add_executable(SoluthmLr2ParserTests "${PROJECT_SOURCE_DIR}/tests/Lr2ParserTests.cpp")
target_link_libraries(SoluthmLr2ParserTests PRIVATE soluthm_skin)
add_test(NAME SoluthmLr2ParserTests COMMAND SoluthmLr2ParserTests "${CMAKE_BINARY_DIR}/Validation")
set_tests_properties(SoluthmLr2ParserTests PROPERTIES TIMEOUT 60)
# Resolution-independent layout: height-based design scale and skin screen anchors.
add_executable(SoluthmResolutionScaleTests "${PROJECT_SOURCE_DIR}/tests/ResolutionScaleTests.cpp")
target_link_libraries(SoluthmResolutionScaleTests PRIVATE soluthm_skin)
add_test(NAME SoluthmResolutionScaleTests COMMAND SoluthmResolutionScaleTests)
set_tests_properties(SoluthmResolutionScaleTests PROPERTIES TIMEOUT 30)

# Optional screen renderer uses the same Direct2D-on-D3D11 path as CompositionPresenter.
add_library(soluthm_skin_render STATIC "${PROJECT_SOURCE_DIR}/src/skin/SkinRenderer.cpp" "${PROJECT_SOURCE_DIR}/src/skin/SkinApplication.cpp")
target_sources(soluthm_skin_render PRIVATE "${PROJECT_SOURCE_DIR}/src/skin/lr2/Lr2Preview.cpp" "${PROJECT_SOURCE_DIR}/src/skin/lr2/Lr2Thumbnail.cpp")
target_link_libraries(soluthm_skin_render PUBLIC soluthm_skin PRIVATE soluthm_skin_inflate d3d11 d2d1 dwrite dxguid msimg32 windowscodecs ole32 gdi32 user32)
# LR2 #IMAGE movies (select background MOVIE) use the BGA video decoder: Media Foundation and bms_core's MPEG-1 fallback.
target_link_libraries(soluthm_skin_render PUBLIC bms_core mfplat mfreadwrite mfuuid)
add_executable(SoluthmLr2PreviewTests "${PROJECT_SOURCE_DIR}/tests/Lr2PreviewTests.cpp")
target_link_libraries(SoluthmLr2PreviewTests PRIVATE soluthm_skin_render bms_core d3d11 d2d1 dcomp dxgi windowscodecs ole32)
add_test(NAME SoluthmLr2PreviewTests COMMAND SoluthmLr2PreviewTests "${CMAKE_BINARY_DIR}/Validation/Lr2Preview")
set_tests_properties(SoluthmLr2PreviewTests PROPERTIES TIMEOUT 60)
add_executable(SoluthmSkinRenderTests "${PROJECT_SOURCE_DIR}/tests/SkinRenderTests.cpp")
target_link_libraries(SoluthmSkinRenderTests PRIVATE soluthm_skin_render d3d11 d2d1 windowscodecs ole32)
add_test(NAME SoluthmSkinRenderTests COMMAND SoluthmSkinRenderTests
    "${PROJECT_SOURCE_DIR}/tests/fixtures/skins/render-layers.semaskin" "${CMAKE_BINARY_DIR}/Validation/SkinRender")
set_tests_properties(SoluthmSkinRenderTests PROPERTIES TIMEOUT 120)
add_executable(SoluthmTextAnimationRenderTests "${PROJECT_SOURCE_DIR}/tests/TextAnimationRenderTests.cpp")
target_link_libraries(SoluthmTextAnimationRenderTests PRIVATE soluthm_skin_render d3d11 d2d1 windowscodecs ole32)
add_test(NAME SoluthmTextAnimationRenderTests COMMAND SoluthmTextAnimationRenderTests "${PROJECT_SOURCE_DIR}/tests/fixtures/skins/render-layers.semaskin")
set_tests_properties(SoluthmTextAnimationRenderTests PROPERTIES TIMEOUT 60)

# Native gear for 5K/10K/14K/PMS (extensions.gearModes) and the editor's per-mode editing.
add_executable(SoluthmGearModeTests "${PROJECT_SOURCE_DIR}/tests/GearModeTests.cpp" "${PROJECT_SOURCE_DIR}/src/app.rc")
target_include_directories(SoluthmGearModeTests PRIVATE "${PROJECT_SOURCE_DIR}/src" "${PROJECT_SOURCE_DIR}/tests")
target_link_libraries(SoluthmGearModeTests PRIVATE soluthm_skin_render d3d11 d2d1 windowscodecs ole32)
add_test(NAME SoluthmGearModeTests COMMAND SoluthmGearModeTests "${PROJECT_SOURCE_DIR}/Assets/Skins/DefaultSkin/DefaultReference.semaskin")
set_tests_properties(SoluthmGearModeTests PROPERTIES TIMEOUT 120)
# Partial beatoraja JSON play-skin conversion (docs/BeatorajaSkinSupport.md).
add_executable(SoluthmBeatorajaSkinTests "${PROJECT_SOURCE_DIR}/tests/BeatorajaSkinTests.cpp")
target_link_libraries(SoluthmBeatorajaSkinTests PRIVATE soluthm_skin)
add_test(NAME SoluthmBeatorajaSkinTests COMMAND SoluthmBeatorajaSkinTests "${CMAKE_BINARY_DIR}/Validation")
set_tests_properties(SoluthmBeatorajaSkinTests PROPERTIES TIMEOUT 30)
