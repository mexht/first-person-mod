// Offline test for src/camera_capture.h: a synthetic PE image with the real
// RVAs and call shape. Builds and runs on Linux under Wine.
//
//   x86_64-w64-mingw32-g++ -std=c++20 -O2 -o camera_capture_test.exe ^
//       tests/camera_capture_test.cpp
//   wine camera_capture_test.exe

#include "../src/camera_capture.h"
#include "synthetic_image.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::uint8_t* const base = synth::Build();
    if (!base) {
        std::printf("FAIL could not allocate the synthetic image\n");
        return 1;
    }
    auto* const site = base + synth::kSiteOff;

    std::int32_t originalRel = 0;
    std::memcpy(&originalRel, site + 1, 4);

    {
        fp::CameraCapture capture;
        alignas(16) std::uint8_t object[0x200] = {};

        const bool installed = capture.Install(reinterpret_cast<std::uintptr_t>(base));
        Check(installed, "Install on the matching image");
        if (!installed) std::printf("     %s\n", capture.error());
        Check(capture.patched() == installed, "patched() matches Install");
        if (installed) {
            // FindCave returns p + 8 + alignment: the stub starts 0x10 bytes into
            // the run for this image.
            Check(std::memcmp(base + synth::kCaveOff + 0x10, "\xCC\xCC\xCC", 3) != 0,
                  "stub was written into the cave");

            synth::CallSite(base, object);
            Check(capture.camera == reinterpret_cast<std::uintptr_t>(object), "stub records the camera object in RCX");

            capture.Uninstall();
            Check(!capture.patched(), "patched() is false after Uninstall");
            std::int32_t nowRel = 0;
            std::memcpy(&nowRel, site + 1, 4);
            Check(nowRel == originalRel, "call site points at the original function again");
            Check(std::memcmp(base + synth::kCaveOff, "\xCC", 1) == 0, "cave is int3 padding again");

            capture.camera = 0;
            synth::CallSite(base, object);
            Check(capture.camera == 0, "the restored call no longer captures");
        }
    }

    {
        fp::CameraCapture capture;
        auto* bad = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, synth::kImageSize, MEM_COMMIT | MEM_RESERVE,
                                                           PAGE_EXECUTE_READWRITE));
        std::memcpy(bad, base, synth::kImageSize);
        bad[synth::kSiteOff] = 0x90;  // not a call
        Check(!capture.Install(reinterpret_cast<std::uintptr_t>(bad)), "Install refuses a wrong call site");
        Check(capture.error()[0] != 0, "the refusal has a message");
        VirtualFree(bad, 0, MEM_RELEASE);
    }

    VirtualFree(base, 0, MEM_RELEASE);
    std::printf("%s (%d failure(s))\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
