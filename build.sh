#!/usr/bin/env bash
# Build first_person.asi with MinGW-w64. Run from anywhere.
#
#   ./build.sh            build build/first_person.asi
#   ./build.sh install    also copy it to the ViceHook mods folder
#   ./build.sh test       build and run the offline camera-capture test under Wine
#   ./build.sh scripttest build and run the plugin script against a stand-in ViceHook
#   ./build.sh real       build and run the patch against a private copy of the game image
#   ./build.sh install test scripttest real
#
# Environment:
#   VICEHOOK_SDK_INC  ViceHook SDK headers (required)
#   VICEHOOK_MODS     folder with ViceHook.dll (required)
#   CXX               cross compiler (default x86_64-w64-mingw32-g++)
#   CC                C compiler (default x86_64-w64-mingw32-gcc)
#   WINE_BIN          Wine/Proton wine to run the tests (default: wine)
#   GAME_EXE          game image for the real-image test
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
version=$(cat "$root/VERSION")
sdk_inc=${VICEHOOK_SDK_INC:-}
mods=${VICEHOOK_MODS:-}
cxx=${CXX:-x86_64-w64-mingw32-g++}
wine=${WINE_BIN:-wine}

if [[ -z "$sdk_inc" || ! -f "$sdk_inc/main.h" ]]; then
    echo "set VICEHOOK_SDK_INC to the ViceHook sdk/inc folder" >&2
    exit 1
fi
if [[ -z "$mods" || ! -f "$mods/ViceHook.dll" ]]; then
    echo "set VICEHOOK_MODS to the folder with ViceHook.dll" >&2
    exit 1
fi

mkdir -p "$root/build"
common=(-std=c++20 -O2 -Wall -Wextra -DNOMINMAX -DWIN32_LEAN_AND_MEAN)
cc=${CC:-x86_64-w64-mingw32-gcc}
minhook="$root/third_party/minhook"

echo "building build/first_person.asi v$version"
mkdir -p "$root/build/minhook"
for src in buffer hook trampoline hde/hde64; do
    obj="$root/build/minhook/${src//\//_}.o"
    "$cc" -O2 -DNDEBUG -I"$minhook/include" -I"$minhook/src" -c "$minhook/src/$src.c" -o "$obj"
done
"$cxx" "${common[@]}" -shared -s -fno-exceptions -fno-rtti -static-libgcc -static-libstdc++ \
    -Wno-unused-parameter -Wno-class-memaccess \
    -I"$sdk_inc" -I"$minhook/include" -o "$root/build/first_person.asi" "$root/src/first_person.cpp" \
    "$root/build/minhook"/*.o -L"$mods" -l:ViceHook.dll

if [[ " $* " == *" test "* ]]; then
    echo "building build/camera_capture_test.exe"
    "$cxx" "${common[@]}" -static-libgcc -static-libstdc++ \
        -o "$root/build/camera_capture_test.exe" "$root/tests/camera_capture_test.cpp"
    echo "running the offline test with $wine"
    ( cd "$root" && WINEDEBUG=-all "$wine" build/camera_capture_test.exe )
fi

if [[ " $* " == *" scripttest "* ]]; then
    echo "building build/scripttest (stand-in ViceHook + plugin script test)"
    mkdir -p "$root/build/scripttest"
    "$cxx" "${common[@]}" -shared -o "$root/build/scripttest/ViceHook.dll" "$root/tests/fake_vicehook.cpp"
    cp "$root/build/first_person.asi" "$root/build/scripttest/first_person.asi"
    rm -f "$root/build/scripttest/first_person.ini"
    "$cxx" "${common[@]}" -static-libgcc -static-libstdc++ -o "$root/build/script_test.exe" "$root/tests/script_test.cpp"
    winroot="Z:${root//\//\\}"
    for saved in -1 2; do
        echo "initial requested mode: $saved"
        ( cd "$root" && WINEDEBUG=-all "$wine" build/script_test.exe \
            "$winroot\\build\\scripttest\\ViceHook.dll" "$winroot\\build\\scripttest\\first_person.asi" "$saved" )
    done
fi

if [[ " $* " == *" real "* ]]; then
    exe=${GAME_EXE:-}
    if [[ -z "$exe" || ! -f "$exe" ]]; then
        echo "set GAME_EXE to the game image for the real-image test" >&2
        exit 1
    fi
    echo "building build/real_image_test.exe"
    "$cxx" "${common[@]}" -static -o "$root/build/real_image_test.exe" "$root/tests/real_image_test.cpp"
    winpath="Z:${exe//\//\\}"
    echo "patching a private copy of $exe with $wine"
    ( cd "$root" && WINEDEBUG=-all "$wine" build/real_image_test.exe "$winpath" )
fi

if [[ " $* " == *" install "* ]]; then
    cp "$root/build/first_person.asi" "$mods/first_person.asi"
    echo "installed $mods/first_person.asi"
    echo "start the game, or press Insert in game to reload ViceHook plugins"
fi
