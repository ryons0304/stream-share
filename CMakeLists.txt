cmake_minimum_required(VERSION 3.28)
project(stream-share VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
option(STREAM_SHARE_BUILD_PLUGIN "Build OBS plugin" ON)
option(STREAM_SHARE_OBS_SMOKE "Include isolated OBS UI integration checks (test builds only)" OFF)
option(STREAM_SHARE_PROFILE_PROBE "Build the experimental read-only OBS profile probe (macOS)" OFF)
option(STREAM_SHARE_PANEL_PROBE "Exercise a local browser-panel fixture in the isolated OBS smoke test" OFF)
option(STREAM_SHARE_LIVE_DOCK_PROBE "Build a temporary live Dock test module instead of the normal plugin" OFF)
find_package(Qt6 REQUIRED COMPONENTS Core Widgets)
# Qt 6.5's OpenGL wrapper adds AGL even on SDKs where Apple removed it.
# Stream Share does not use AGL directly.
if(APPLE AND Qt6_VERSION VERSION_EQUAL "6.5.3" AND TARGET WrapOpenGL::WrapOpenGL)
  get_target_property(opengl_links WrapOpenGL::WrapOpenGL INTERFACE_LINK_LIBRARIES)
  list(FILTER opengl_links EXCLUDE REGEX "(AGL\\.framework$|-framework AGL$)")
  set_property(TARGET WrapOpenGL::WrapOpenGL PROPERTY INTERFACE_LINK_LIBRARIES "${opengl_links}")
endif()

function(stream_share_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endfunction()

add_library(stream-share-core STATIC src/share.cpp)
target_include_directories(stream-share-core PUBLIC src)
target_link_libraries(stream-share-core PUBLIC Qt6::Core)
set_target_properties(stream-share-core PROPERTIES POSITION_INDEPENDENT_CODE ON)
stream_share_warnings(stream-share-core)

include(CTest)
if(BUILD_TESTING)
  add_executable(stream-share-tests tests/share_tests.cpp)
  target_link_libraries(stream-share-tests PRIVATE stream-share-core)
  stream_share_warnings(stream-share-tests)
  add_test(NAME stream-share-core COMMAND stream-share-tests)
  find_program(STREAM_SHARE_NODE_EXECUTABLE NAMES node)
  if(STREAM_SHARE_NODE_EXECUTABLE)
    add_test(NAME stream-share-title-script
      COMMAND "${STREAM_SHARE_NODE_EXECUTABLE}" --test
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/twitch_title_script_test.js")
  endif()
endif()

if(STREAM_SHARE_BUILD_PLUGIN)
  set(locale_files
    "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/en-US.ini"
    "${CMAKE_CURRENT_SOURCE_DIR}/data/locale/ja-JP.ini")
  if(STREAM_SHARE_LIVE_DOCK_PROBE)
    if(STREAM_SHARE_OBS_SMOKE)
      message(FATAL_ERROR "The live Dock probe and isolated smoke build are separate")
    endif()
    add_library(stream-share MODULE tests/live_dock_probe.cpp)
    set_target_properties(stream-share PROPERTIES AUTOMOC ON)
    set(OBS_BROWSER_SOURCE "" CACHE PATH "Official matching obs-browser source tree")
    if(NOT EXISTS "${OBS_BROWSER_SOURCE}/panel/browser-panel.hpp")
      message(FATAL_ERROR "Set OBS_BROWSER_SOURCE to the matching obs-browser source tree")
    endif()
    target_include_directories(stream-share SYSTEM PRIVATE "${OBS_BROWSER_SOURCE}/panel")
  else()
    add_library(stream-share MODULE src/plugin.cpp src/twitch_dock.cpp src/twitch_dock.hpp)
    set_target_properties(stream-share PROPERTIES AUTOMOC ON)
    set(OBS_BROWSER_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/.deps/obs-browser-08a0ada1d77b7003735823ff07cf1be1fb427ac1" CACHE PATH "Official matching obs-browser source tree")
    if(NOT EXISTS "${OBS_BROWSER_SOURCE}/panel/browser-panel.hpp")
      message(FATAL_ERROR "Set OBS_BROWSER_SOURCE to the matching obs-browser source tree")
    endif()
    target_include_directories(stream-share SYSTEM PRIVATE "${OBS_BROWSER_SOURCE}/panel")
  endif()
  target_link_libraries(stream-share PRIVATE Qt6::Widgets stream-share-core)
  target_compile_definitions(stream-share PRIVATE STREAM_SHARE_VERSION="${PROJECT_VERSION}")
  stream_share_warnings(stream-share)
  set_target_properties(stream-share PROPERTIES PREFIX "")
  if(STREAM_SHARE_OBS_SMOKE)
    target_sources(stream-share PRIVATE tests/obs_smoke.cpp)
    target_compile_definitions(stream-share PRIVATE STREAM_SHARE_OBS_SMOKE)
    set_target_properties(stream-share PROPERTIES AUTOMOC ON)
    if(STREAM_SHARE_PANEL_PROBE)
      set(OBS_BROWSER_SOURCE "" CACHE PATH "Official matching obs-browser source tree")
      if(NOT EXISTS "${OBS_BROWSER_SOURCE}/panel/browser-panel.hpp")
        message(FATAL_ERROR "Set OBS_BROWSER_SOURCE to the matching obs-browser source tree")
      endif()
      target_sources(stream-share PRIVATE tests/browser_panel_probe.cpp)
      target_include_directories(stream-share SYSTEM PRIVATE "${OBS_BROWSER_SOURCE}/panel")
      target_compile_definitions(stream-share PRIVATE STREAM_SHARE_PANEL_PROBE)
    endif()
  endif()

  if(APPLE)
    set(OBS_APP "" CACHE PATH "Path to the matching OBS application")
    set(OBS_SOURCE "" CACHE PATH "Path to the matching official OBS source tree")
    set(OBS_DEPS "" CACHE PATH "Path to matching prebuilt OBS dependencies")
    set(obs_frontend_headers "${OBS_SOURCE}/frontend/api")
    if(NOT EXISTS "${obs_frontend_headers}/obs-frontend-api.h")
      set(obs_frontend_headers "${OBS_SOURCE}/UI/obs-frontend-api")
    endif()
    if(NOT EXISTS "${OBS_APP}/Contents/Frameworks/libobs.framework/libobs" OR
       NOT EXISTS "${obs_frontend_headers}/obs-frontend-api.h" OR
       (NOT EXISTS "${OBS_DEPS}/include/simde/x86/sse2.h" AND
        NOT EXISTS "${OBS_SOURCE}/libobs/util/simde/x86/sse2.h"))
      message(FATAL_ERROR "Set OBS_APP, OBS_SOURCE and OBS_DEPS to matching OBS application, sources and dependencies")
    endif()
    # Check the ABI and Qt headers against the installed OBS bundle before linking.
    execute_process(COMMAND /usr/libexec/PlistBuddy -c "Print CFBundleShortVersionString"
      "${OBS_APP}/Contents/Info.plist" OUTPUT_VARIABLE obs_app_version
      OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND /usr/libexec/PlistBuddy -c "Print CFBundleVersion"
      "${OBS_APP}/Contents/Frameworks/QtCore.framework/Resources/Info.plist"
      OUTPUT_VARIABLE obs_qt_version OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    foreach(component MAJOR MINOR PATCH)
      file(STRINGS "${OBS_SOURCE}/libobs/obs-config.h" version_line
        REGEX "^#define LIBOBS_API_${component}_VER [0-9]+$")
      string(REGEX MATCH "[0-9]+$" obs_source_${component} "${version_line}")
    endforeach()
    set(obs_source_version "${obs_source_MAJOR}.${obs_source_MINOR}.${obs_source_PATCH}")
    if(NOT obs_app_version VERSION_EQUAL obs_source_version OR NOT obs_qt_version VERSION_EQUAL Qt6_VERSION)
      message(FATAL_ERROR "OBS app/source or Qt version mismatch: OBS ${obs_app_version}/${obs_source_version}, Qt ${obs_qt_version}/${Qt6_VERSION}")
    endif()
    set(OBS_RELEASE_CANDIDATE 0)
    set(OBS_BETA 0)
    configure_file("${OBS_SOURCE}/libobs/obsconfig.h.in" obsconfig.h @ONLY)
    target_include_directories(stream-share SYSTEM PRIVATE
      "${OBS_SOURCE}/libobs" "${obs_frontend_headers}" "${CMAKE_CURRENT_BINARY_DIR}"
      "${OBS_DEPS}/include")
    target_link_libraries(stream-share PRIVATE
      "-Wl,${OBS_APP}/Contents/Frameworks/libobs.framework/Versions/A/libobs"
      "${OBS_APP}/Contents/Frameworks/libobs-frontend-api.1.dylib")
    set_target_properties(stream-share PROPERTIES
      BUNDLE TRUE BUNDLE_EXTENSION plugin
      MACOSX_BUNDLE_GUI_IDENTIFIER "com.streamshare.obs"
      MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in"
      BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "@executable_path/../Frameworks")
    if(STREAM_SHARE_PROFILE_PROBE)
      add_executable(stream-share-profile-probe tests/twitch_profile_probe.cpp)
      target_include_directories(stream-share-profile-probe SYSTEM PRIVATE
        "${OBS_SOURCE}/libobs")
      target_link_libraries(stream-share-profile-probe PRIVATE stream-share-core
        "-Wl,${OBS_APP}/Contents/Frameworks/libobs.framework/Versions/A/libobs")
      set_target_properties(stream-share-profile-probe PROPERTIES
        BUILD_RPATH "${OBS_APP}/Contents/Frameworks")
      stream_share_warnings(stream-share-profile-probe)
      if(BUILD_TESTING)
        add_test(NAME stream-share-profile-probe COMMAND stream-share-profile-probe)
      endif()
    endif()
    # Refresh and sign the bundle even when only the translations change.
    set_property(TARGET stream-share APPEND PROPERTY LINK_DEPENDS "${locale_files}")
    add_custom_command(TARGET stream-share POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_DIR:stream-share>/Contents/Resources/locale"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${locale_files} "$<TARGET_BUNDLE_DIR:stream-share>/Contents/Resources/locale/"
      COMMAND /usr/bin/codesign --force --sign - "$<TARGET_BUNDLE_DIR:stream-share>"
      VERBATIM)
  else()
    if(WIN32 AND NOT Qt6_VERSION VERSION_EQUAL "6.5.3")
      message(FATAL_ERROR "OBS 30.0.0 requires Qt 6.5.3, found ${Qt6_VERSION}")
    endif()
    find_package(libobs 30.0.0 EXACT CONFIG REQUIRED)
    find_package(obs-frontend-api 30.0.0 EXACT CONFIG REQUIRED)
    target_link_libraries(stream-share PRIVATE OBS::libobs OBS::obs-frontend-api)
  endif()

  # Test-only modules must never be installed or packaged for users.
  if(NOT STREAM_SHARE_OBS_SMOKE AND NOT STREAM_SHARE_LIVE_DOCK_PROBE)
    if(APPLE)
      install(TARGETS stream-share LIBRARY DESTINATION . BUNDLE DESTINATION .)
      set(package_arch "${CMAKE_OSX_ARCHITECTURES}")
      if(NOT package_arch)
        set(package_arch "${CMAKE_SYSTEM_PROCESSOR}")
      endif()
      string(REPLACE ";" "-" package_arch "${package_arch}")
      set(package_platform "macos-${package_arch}")
    elseif(WIN32)
      install(TARGETS stream-share LIBRARY DESTINATION stream-share/bin/64bit RUNTIME DESTINATION stream-share/bin/64bit)
      install(FILES ${locale_files} DESTINATION stream-share/data/locale)
      set(package_platform "windows-x64")
    endif()
    if(DEFINED package_platform)
      file(READ "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE" gpl_text)
      file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/LICENSE.txt"
        "Stream Share ${PROJECT_VERSION}\n"
        "Copyright (C) 2026 Stream Share contributors\n"
        "SPDX-License-Identifier: GPL-2.0-or-later\n"
        "This program comes with ABSOLUTELY NO WARRANTY.\n"
        "Source: https://github.com/ryons0304/stream-share/releases/download/v${PROJECT_VERSION}/stream-share-${PROJECT_VERSION}-source.zip\n\n"
        "${gpl_text}")
      install(FILES "${CMAKE_CURRENT_BINARY_DIR}/LICENSE.txt" DESTINATION .)
      set(CPACK_GENERATOR ZIP)
      set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
      set(CPACK_PACKAGE_FILE_NAME "stream-share-${PROJECT_VERSION}-${package_platform}-preview")
      include(CPack)
    endif()
  endif()
endif()
