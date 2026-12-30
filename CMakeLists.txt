cmake_minimum_required(VERSION 3.25)

project(onz VERSION 0.2.0 LANGUAGES CXX)

if(NOT MSVC)
  message(FATAL_ERROR "ONZ core exige MSVC x64 (cl.exe). Rode tools/devshell.ps1 antes do cmake.")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_MSVC_RUNTIME_LIBRARY)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_executable(onz-core
  src/core/main.cpp
  src/core/common.cpp
  src/core/proc/proc.cpp
  src/core/mem/mem.cpp
  src/core/offsets/offsets.cpp
  src/core/gate/gate.cpp
  src/core/entities/entities.cpp
  src/core/target/target.cpp
  src/core/aim/aim.cpp
  src/core/assist/assist.cpp
  src/core/human/human.cpp
  src/core/input/keys.cpp
  src/core/config/config.cpp
  src/core/stats/stats.cpp
  src/core/session/session.cpp
  src/core/ipc/ipc.cpp
)

target_include_directories(onz-core PRIVATE
  src
  third_party
)

target_compile_definitions(onz-core PRIVATE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
  UNICODE
  _UNICODE
  ONZ_VERSION="${PROJECT_VERSION}"
)

target_compile_options(onz-core PRIVATE
  /W4
  /permissive-
  /utf-8
  /Zc:__cplusplus
  /EHsc
)

target_link_libraries(onz-core PRIVATE
  psapi
  bcrypt
  user32
  winmm
)

set_target_properties(onz-core PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_executable(onz-panel
  src/panel/main.cpp
  src/panel/overlay.cpp
  src/panel/esp.cpp
  src/panel/menu.cpp
  src/panel/menu_config.cpp
  src/panel/menu_info.cpp
  src/panel/panel_ipc.cpp
  src/core/common.cpp
  src/core/proc/proc.cpp
  src/core/mem/mem.cpp
  src/core/offsets/offsets.cpp
  src/core/gate/gate.cpp
  src/core/entities/entities.cpp
  src/core/target/target.cpp
  src/core/human/human.cpp
  src/core/input/keys.cpp
  src/core/config/config.cpp
  src/core/stats/stats.cpp
  src/core/aim/aim.cpp
  src/core/session/session.cpp
  src/core/ipc/ipc.cpp
  third_party/imgui/imgui.cpp
  third_party/imgui/imgui_draw.cpp
  third_party/imgui/imgui_tables.cpp
  third_party/imgui/imgui_widgets.cpp
  third_party/imgui/imgui_stdlib.cpp
  third_party/imgui/imgui_impl_win32.cpp
  third_party/imgui/imgui_impl_dx11.cpp
)

target_include_directories(onz-panel PRIVATE
  src
  third_party
)

target_compile_definitions(onz-panel PRIVATE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
  UNICODE
  _UNICODE
  ONZ_VERSION="${PROJECT_VERSION}"
)

target_compile_options(onz-panel PRIVATE
  /W4
  /permissive-
  /utf-8
  /Zc:__cplusplus
  /EHsc
)

target_link_libraries(onz-panel PRIVATE
  psapi
  bcrypt
  user32
  winmm
  d3d11
  dxgi
  d3dcompiler
)

set_target_properties(onz-panel PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

enable_testing()

add_executable(onz_tests
  tests/core_tests.cpp
  src/core/common.cpp
  src/core/mem/mem.cpp
  src/core/offsets/offsets.cpp
  src/core/entities/entities.cpp
  src/core/target/target.cpp
  src/core/aim/aim.cpp
  src/core/assist/assist.cpp
  src/core/human/human.cpp
  src/core/input/keys.cpp
  src/core/config/config.cpp
  src/core/stats/stats.cpp
  src/core/ipc/ipc.cpp
)

target_include_directories(onz_tests PRIVATE
  src
  third_party
)

target_compile_definitions(onz_tests PRIVATE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
  UNICODE
  _UNICODE
  ONZ_VERSION="${PROJECT_VERSION}"
  ONZ_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

target_compile_options(onz_tests PRIVATE
  /W4
  /permissive-
  /utf-8
  /Zc:__cplusplus
  /EHsc
)

target_link_libraries(onz_tests PRIVATE
  bcrypt
  user32
)

set_target_properties(onz_tests PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME onz_core_tests COMMAND onz_tests)
