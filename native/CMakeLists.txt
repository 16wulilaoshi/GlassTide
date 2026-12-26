cmake_minimum_required(VERSION 3.25)
project(atrium_native VERSION 3.3.0 LANGUAGES CXX RC)
option(ATRIUM_DEVELOPMENT "Run without changing installed-app registration or Windows startup" ON)
option(ATRIUM_ASAN "Build with AddressSanitizer" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static CRT: the core starts even if no runtime is installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo,Release>:Embedded>")
# Target Windows 10+ across the native tree so WM_POINTER* and WM_TOUCH APIs are declared.
add_compile_definitions(WINVER=0x0A00 _WIN32_WINNT=0x0A00)
# Release keeps its symbols (a .pdb beside the .exe, not shipped), so a hang or a crash can be
# read; the optimisations are the same.
if(ATRIUM_ASAN)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/fsanitize=address>")
    add_link_options("$<$<CONFIG:Release>:/DEBUG;/INCREMENTAL:NO;/OPT:NOICF>")
else()
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/guard:cf>")
    add_link_options(/GUARD:CF /CETCOMPAT "$<$<CONFIG:Release>:/DEBUG;/OPT:REF;/OPT:ICF>")
endif()

# Avoid embedding machine-specific source paths in C++/WinRT error metadata.
add_compile_definitions(WINRT_NO_SOURCE_LOCATION)
add_subdirectory(indexer)
add_subdirectory(core)

option(ATRIUM_BUILD_TESTS "Build native regression checks" OFF)
if(ATRIUM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Offline reference frames for the production glass shader, no desktop capture.
add_executable(deck_neck_check EXCLUDE_FROM_ALL tools/neck.cpp)
target_include_directories(deck_neck_check PRIVATE core)
target_compile_options(deck_neck_check PRIVATE /utf-8)
target_compile_definitions(deck_neck_check PRIVATE UNICODE _UNICODE)
target_link_libraries(deck_neck_check PRIVATE d3d11 d3dcompiler dxguid ole32 windowscodecs)
