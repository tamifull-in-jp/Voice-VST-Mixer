cmake_minimum_required(VERSION 3.22)
project(ApoProbe VERSION 0.1.7 LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "ApoProbe is Windows-only (APO / audiodg).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static CRT: the DLL is loaded by audiodg.exe (SYSTEM), so do not depend on
# a separately installed VC++ redistributable being visible to that process.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_library(ApoProbe SHARED Source/ApoProbe.cpp Source/ApoProbe.def)
target_compile_definitions(ApoProbe PRIVATE NOMINMAX UNICODE _UNICODE)
target_link_libraries(ApoProbe PRIVATE ole32 advapi32)

add_executable(ApoProbeTool Source/ApoProbeTool.cpp)
target_compile_definitions(ApoProbeTool PRIVATE NOMINMAX UNICODE _UNICODE)
target_link_libraries(ApoProbeTool PRIVATE ole32 advapi32 uuid)

if(MSVC)
  # APO DLL must not embed a manifest (Microsoft APO guidance: an embedded
  # manifest triggers APIs forbidden in the protected audiodg environment).
  target_link_options(ApoProbe PRIVATE /MANIFEST:NO)
  target_compile_options(ApoProbe PRIVATE /utf-8 /W4)
  target_compile_options(ApoProbeTool PRIVATE /utf-8 /W4)
endif()
