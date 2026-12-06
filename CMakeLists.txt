cmake_minimum_required(VERSION 3.21)
project(first_person_mod VERSION 0.1.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# VICEHOOK_ROOT is the folder with sdk/inc and (for MSVC) ViceHook.lib.
# For a MinGW build, point VICEHOOK_MODS at the folder with ViceHook.dll.
set(VICEHOOK_ROOT "$ENV{VICEHOOK_ROOT}" CACHE PATH "ViceHook SDK root")
set(VICEHOOK_MODS "$ENV{VICEHOOK_MODS}" CACHE PATH "folder with ViceHook.dll (MinGW)")

add_library(first_person SHARED
    src/first_person.cpp
    third_party/minhook/src/buffer.c
    third_party/minhook/src/hook.c
    third_party/minhook/src/trampoline.c
    third_party/minhook/src/hde/hde64.c)
target_include_directories(first_person PRIVATE
    "${VICEHOOK_ROOT}/sdk/inc"
    third_party/minhook/include
    third_party/minhook/src)
target_compile_definitions(first_person PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_target_properties(first_person PROPERTIES SUFFIX ".asi" PREFIX "")

if(MSVC)
    target_compile_options(first_person PRIVATE /W4 /EHa)
    target_link_libraries(first_person PRIVATE "${VICEHOOK_ROOT}/ViceHook.lib")
else()
    target_compile_options(first_person PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-class-memaccess
                                               -fno-exceptions -fno-rtti)
    target_link_libraries(first_person PRIVATE "-L${VICEHOOK_MODS}" "-l:ViceHook.dll")
    target_link_options(first_person PRIVATE -static-libgcc -static-libstdc++)
endif()
