// Offline test against the user's real game dump: copies the PE image into memory
// (no game code runs), then lets CameraCapture patch the real call site and the
// real int3 padding, and checks that Uninstall restores both.
//
//   x86_64-w64-mingw32-g++ -std=c++20 -O2 -o real_image_test.exe tests/real_image_test.cpp
//   wine real_image_test.exe 'Z:\path\to\game_scarlett_master.exe'

#include "../src/camera_capture.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

bool ReadFileBytes(const wchar_t* path, std::vector<std::uint8_t>& out) {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || size.QuadPart > (1ll << 31)) {
        CloseHandle(file);
        return false;
    }
    out.resize(static_cast<std::size_t>(size.QuadPart));
    DWORD read = 0;
    const bool ok = ReadFile(file, out.data(), static_cast<DWORD>(out.size()), &read, nullptr) && read == out.size();
    CloseHandle(file);
    return ok;
}

std::uint8_t* MapImage(const std::vector<std::uint8_t>& file) {
    if (file.size() < 0x100 || file[0] != 'M' || file[1] != 'Z') return nullptr;
    const std::size_t pe = *reinterpret_cast<const std::uint32_t*>(file.data() + 0x3C);
    if (pe + sizeof(IMAGE_NT_HEADERS64) > file.size() || std::memcmp(file.data() + pe, "PE\0\0", 4) != 0) {
        return nullptr;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(file.data() + pe);
    if (nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return nullptr;
    const std::size_t image_size = nt->OptionalHeader.SizeOfImage;
    auto* image = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, image_size, MEM_COMMIT | MEM_RESERVE,
                                                         PAGE_EXECUTE_READWRITE));
    if (!image) return nullptr;
    std::memset(image, 0, image_size);
    std::memcpy(image, file.data(), nt->OptionalHeader.SizeOfHeaders);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        if (sec->PointerToRawData + sec->SizeOfRawData > file.size()) continue;
        const std::size_t n = sec->Misc.VirtualSize < sec->SizeOfRawData ? sec->Misc.VirtualSize : sec->SizeOfRawData;
        std::memcpy(image + sec->VirtualAddress, file.data() + sec->PointerToRawData, n);
    }
    return image;
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::puts("real image test start");
    if (argc != 2) {
        std::printf("usage: real_image_test.exe <game_scarlett_master.exe>\n");
        return 2;
    }
    wchar_t path[MAX_PATH * 4]{};
    if (!MultiByteToWideChar(CP_ACP, 0, argv[1], -1, path, MAX_PATH * 4)) {
        std::printf("FAIL could not convert the path\n");
        return 2;
    }
    std::vector<std::uint8_t> file;
    if (!ReadFileBytes(path, file)) {
        std::printf("FAIL could not read the game image\n");
        return 2;
    }
    std::uint8_t* const image = MapImage(file);
    if (!image) {
        std::printf("FAIL could not map the game image\n");
        return 2;
    }
    const std::size_t pe = *reinterpret_cast<const std::uint32_t*>(file.data() + 0x3C);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(file.data() + pe);
    Check(nt->FileHeader.TimeDateStamp == 1794606036, "game image is build 1794606036");

    auto* const site = image + fp::kRvaCallSite;
    std::int32_t original_rel = 0;
    std::memcpy(&original_rel, site + 1, 4);

    fp::CameraCapture capture;
    const bool installed = capture.Install(reinterpret_cast<std::uintptr_t>(image));
    Check(installed, "Install on the real image");
    if (!installed) std::printf("     %s\n", capture.error());

    std::int32_t patched_rel = 0;
    std::memcpy(&patched_rel, site + 1, 4);
    Check(installed && patched_rel != original_rel, "the real call site was redirected");
    Check(capture.camera == 0, "no camera captured without running the game");

    capture.Uninstall();
    std::int32_t restored_rel = 0;
    std::memcpy(&restored_rel, site + 1, 4);
    Check(restored_rel == original_rel, "the real call site was restored");
    Check(!capture.patched(), "patched() is false after Uninstall");

    VirtualFree(image, 0, MEM_RELEASE);
    std::printf("%s (%d failure(s))\n", g_failures ? "FAILED" : "OK", g_failures);
    return g_failures ? 1 : 0;
}
