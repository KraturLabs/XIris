cmake_minimum_required(VERSION 3.15)
project(sm1test CXX)

# Offline test of the D3D8 shader translator (src/native/sm1.cpp): 32-bit like the DLL it ships in.
#   cmake -S tests/sm1test -B tests/sm1test/build -G "Visual Studio 17 2022" -A Win32 -DCMAKE_SYSTEM_VERSION=10.0.26100.0
#   cmake --build tests/sm1test/build --config Release
#   tests/sm1test/build/Release/sm1test.exe

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

get_filename_component(SM1TEST_REPO "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

add_executable(sm1test
  main.cpp
  ${SM1TEST_REPO}/src/native/sm1.cpp
  ${SM1TEST_REPO}/src/native/sm1.hpp
)
target_include_directories(sm1test PRIVATE ${SM1TEST_REPO}/src/native)
target_compile_definitions(sm1test PRIVATE
  SM1TEST_REPO="${SM1TEST_REPO}"
  WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
target_link_libraries(sm1test PRIVATE d3dcompiler d3d11)
if(MSVC)
  target_compile_options(sm1test PRIVATE /W3 /utf-8)
endif()
