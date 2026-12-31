cmake_minimum_required(VERSION 3.21)

# VERSION is the single source of truth for the version the mod logs and shows.
# Bump it here and nowhere else; src/CMakeLists.txt generates bvr_version.h from
# it at build time, stamped with `git describe`.
project(BioshockVR VERSION 1.7.0 LANGUAGES C CXX)

# BioshockHD.exe is 32-bit x86. Everything we inject must be too.
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR
        "This mod targets a 32-bit game. Build with tools\\build.ps1, or run\n"
        "  cmake --preset win32\n"
        "from an x86 Visual Studio command prompt.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Static CRT: no VC redist dependency inside the game process.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX)

# The Visual Studio generator passes these by itself, Ninja does not. /Oy- keeps frame pointers,
# which walking the logged call stacks needs. /Zc:inline drops unused inline functions from the DLL.
add_compile_options(/Oy- /Zc:inline)

# CMake's RelWithDebInfo default inlines only functions marked inline (/Ob1) and links incrementally, which
# sends every call through a jump table. The D3D11 detours run thousands of times a frame, and there even an
# atomic load was a call. Release links in full and lets the compiler choose what to inline.
string(REPLACE "/Ob1" "/Ob2" CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")
string(REPLACE "/INCREMENTAL" "/INCREMENTAL:NO" CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO
       "${CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO}")

add_subdirectory(third_party)
add_subdirectory(src)
