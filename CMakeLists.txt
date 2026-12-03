cmake_minimum_required(VERSION 3.20)
project(NucleusUnityFixes VERSION 1.0.0 LANGUAGES C CXX)

if(NOT WIN32)
  message(FATAL_ERROR "This project requires a Windows target (x64 or x86)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
  add_compile_options(/utf-8)
endif()

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(MINHOOK_HDE third_party/src/hde/hde64.c)
else()
  set(MINHOOK_HDE third_party/src/hde/hde32.c)
endif()

add_library(minhook STATIC
  third_party/src/buffer.c
  third_party/src/hook.c
  third_party/src/trampoline.c
  ${MINHOOK_HDE}
)
target_include_directories(minhook PUBLIC third_party/include)

add_library(NucleusUnityFixes SHARED
  src/core.cpp
  src/platform.cpp
  src/runtime.cpp
  src/screen_hooks.cpp
  src/prefs.cpp
  src/visual.cpp
  src/main.cpp
)
target_include_directories(NucleusUnityFixes PRIVATE src third_party)
target_link_libraries(NucleusUnityFixes PRIVATE minhook shell32 user32)
target_compile_definitions(NucleusUnityFixes PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
set_target_properties(NucleusUnityFixes PROPERTIES PREFIX "" SUFFIX ".asi")

if(MINGW)
  target_compile_options(NucleusUnityFixes PRIVATE -Wall -Wextra -Wpedantic)
  target_link_options(NucleusUnityFixes PRIVATE -static -static-libgcc -static-libstdc++)
elseif(MSVC)
  target_compile_options(NucleusUnityFixes PRIVATE /W4 /EHsc)
endif()
