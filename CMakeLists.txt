cmake_minimum_required(VERSION 3.20)

project(NordicWidgets VERSION 1.1.4 LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR
    "NordicWidgets is a Windows-only native application. Configure with MSVC on Windows "
    "(see README.md), or use scripts/toolchains/mingw-w64-linux.cmake for a cross-compile "
    "verification build on Linux.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type (Debug/Release)" FORCE)
endif()

option(NW_STATIC_CRT "Statically link the C/C++ runtime (/MT, /MTd) with MSVC" ON)

set(NW_SOURCES
  src/main.cpp
  src/core/Autostart.cpp
  src/core/Config.cpp
  src/core/DesktopIcons.cpp
  src/core/DesktopLayerAdapter.cpp
  src/core/FontManager.cpp
  src/core/InlineEditor.cpp
  src/core/GridMetrics.cpp
  src/core/Json.cpp
  src/core/Log.cpp
  src/core/TrayIcon.cpp
  src/core/Utf.cpp
  src/core/WidgetBase.cpp
  src/core/WidgetHost.cpp
  src/core/WidgetRegistry.cpp
  src/manager/ManagerWindow.cpp
  src/widgets/CalendarWidget.cpp
  src/widgets/ClockWidget.cpp
  src/widgets/MemoWidget.cpp
  src/widgets/TodoWidget.cpp
  resources/app.rc
)

add_executable(NordicWidgets WIN32 ${NW_SOURCES})

target_include_directories(NordicWidgets PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/src
  ${CMAKE_CURRENT_SOURCE_DIR}/src/core
  ${CMAKE_CURRENT_SOURCE_DIR}/resources
)

target_compile_definitions(NordicWidgets PRIVATE
  UNICODE
  _UNICODE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
  WINVER=0x0A00
  _WIN32_WINNT=0x0A00
  _WIN32_IE=0x0A00
  NTDDI_VERSION=0x0A000000
)

target_link_libraries(NordicWidgets PRIVATE
  user32
  gdi32
  shell32
  ole32
  oleaut32
  uuid
  comctl32
  advapi32
)

if(MSVC)
  target_compile_options(NordicWidgets PRIVATE
    /W4
    /permissive-
    /utf-8
    /EHsc
    /Zc:__cplusplus
  )
  if(NW_STATIC_CRT)
    # /MT (Release) or /MTd (Debug): no VC++ redistributable needed at run time.
    set_property(TARGET NordicWidgets PROPERTY MSVC_RUNTIME_LIBRARY
      "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  endif()
  # The application manifest is embedded through resources/app.rc; disable the linker's
  # own manifest generation so the manifest is not embedded twice.
  target_link_options(NordicWidgets PRIVATE /MANIFEST:NO)
elseif(MINGW)
  # MinGW-w64 GCC 10 at -O2 mis-devirtualised calls on the file-local UIA abstract structs
  # to __cxa_pure_virtual (see docs/UIA_DESKTOP_ICONS.md). The UIA bindings now use raw
  # vtable-slot calls; keep devirtualisation off here as defence in depth. MSVC unaffected.
  target_compile_options(NordicWidgets PRIVATE -Wall -Wextra -Wno-unused-parameter
    -Wno-cast-function-type -fno-devirtualize)
  target_link_options(NordicWidgets PRIVATE
    -municode
    -static
    -static-libgcc
    -static-libstdc++
  )
endif()

# ---------------------------------------------------------------------------
# Run-time output layout
#   build-<preset>/bin/<Config>/NordicWidgets.exe is the only required file.
# ---------------------------------------------------------------------------
set_target_properties(NordicWidgets PROPERTIES
  OUTPUT_NAME "NordicWidgets"
  DEBUG_POSTFIX ""
)

option(NW_BUILD_TESTS "Build the host-side logic tests (JSON codec, calendar math, state shapes)" OFF)
if(NW_BUILD_TESTS)
  add_executable(NordicLogicTests
    tests/test_logic.cpp
    src/core/Json.cpp
  )
  target_include_directories(NordicLogicTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
  )
  if(MSVC)
    target_compile_options(NordicLogicTests PRIVATE /utf-8 /W4)
  endif()
endif()

install(TARGETS NordicWidgets RUNTIME DESTINATION .)
install(FILES config/widgets.example.json DESTINATION config)
install(FILES README.md DESTINATION .)
