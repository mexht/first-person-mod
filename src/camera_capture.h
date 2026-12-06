// Capture of the game's camera controller object, for the built-in first-person mode.
//
// GTA VI (Xbox Series 1.0.2.1) updates the gameplay camera in a function at RVA
// 0xAA00F0. One direct call to it (RVA 0x4224457) is redirected through a small
// stub in int3 padding in .text. The stub stores the function's `this` (RCX) in
// `camera` and jumps to the original function, so no game code is moved.
//
// The header has no dependency on ViceHook: tests/camera_capture_test.cpp builds
// a synthetic image and exercises Install/Uninstall under Wine.
#pragma once

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace fp {

inline constexpr std::uintptr_t kRvaCallSite = 0x04224457;   // direct call to camera_update
inline constexpr std::uintptr_t kRvaCameraUpdate = 0x00AA00F0;
inline constexpr std::size_t kStubSize = 25;
inline constexpr std::size_t kCaveMin = 48;

class CameraCapture {
public:
    // The camera controller seen by the last camera update (0 until the game
    // updates the camera once). Written by the stub on the game's camera thread.
    alignas(8) volatile std::uintptr_t camera = 0;

    bool Install(std::uintptr_t base) {
        site_ = reinterpret_cast<std::uint8_t*>(base + kRvaCallSite);
        const std::uintptr_t target = base + kRvaCameraUpdate;

        std::int32_t rel = 0;
        std::memcpy(&rel, site_ + 1, 4);
        if (site_[0] != 0xE8 || reinterpret_cast<std::uintptr_t>(site_) + 5 + rel != target) {
            return Fail("camera call site does not match this build");
        }
        static const std::uint8_t prologue[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE};
        if (std::memcmp(reinterpret_cast<const void*>(target), prologue, sizeof(prologue)) != 0) {
            return Fail("camera update does not match this build");
        }

        cave_ = FindCave(base, reinterpret_cast<std::uintptr_t>(site_));
        if (!cave_) return Fail("no int3 padding found for the capture stub");
        for (std::size_t i = 0; i < kStubSize; ++i) {
            if (cave_[i] != 0xCC) return Fail("the int3 padding is not free");
            caveOriginal_[i] = cave_[i];
        }

        siteProtect_ = ProtectOf(site_);
        caveProtect_ = ProtectOf(cave_);
        originalRel_ = rel;

        // mov rax, &camera ; mov [rax], rcx ; mov rax, target ; jmp rax
        std::uint8_t code[kStubSize];
        const std::uintptr_t slot = reinterpret_cast<std::uintptr_t>(&camera);
        code[0] = 0x48;
        code[1] = 0xB8;
        std::memcpy(code + 2, &slot, 8);
        code[10] = 0x48;
        code[11] = 0x89;
        code[12] = 0x08;
        code[13] = 0x48;
        code[14] = 0xB8;
        std::memcpy(code + 15, &target, 8);
        code[23] = 0xFF;
        code[24] = 0xE0;

        DWORD old = 0;
        if (!VirtualProtect(cave_, kStubSize, PAGE_EXECUTE_READWRITE, &old)) {
            return Fail("VirtualProtect on the padding failed");
        }
        std::memcpy(cave_, code, kStubSize);
        VirtualProtect(cave_, kStubSize, caveProtect_ ? caveProtect_ : old, &old);
        FlushInstructionCache(GetCurrentProcess(), cave_, kStubSize);

        const std::int64_t newRel64 = static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(cave_)) -
                                      static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(site_) + 5);
        if (newRel64 < INT32_MIN || newRel64 > INT32_MAX) {
            RestoreCave();
            return Fail("the capture stub is out of reach of the call site");
        }
        if (!WriteRel32(static_cast<std::int32_t>(newRel64))) {
            RestoreCave();
            return Fail("could not patch the camera call site");
        }

        patched_ = true;
        return true;
    }

    void Uninstall() {
        if (!patched_) return;
        patched_ = false;

        // Point the call at the game's function again first. Any camera thread
        // already inside the stub finishes there; the module stays mapped while
        // DllMain runs, and the short wait covers that window.
        WriteRel32(originalRel_);
        Sleep(50);
        RestoreCave();
    }

    bool patched() const { return patched_; }
    const char* error() const { return error_; }

private:
    static DWORD ProtectOf(const void* address) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(address, &mbi, sizeof(mbi)) != sizeof(mbi)) return 0;
        return mbi.Protect;
    }

    bool Fail(const char* message) {
        std::snprintf(error_, sizeof(error_), "%s", message);
        return false;
    }

    static std::uint8_t* FindCave(std::uintptr_t base, std::uintptr_t from) {
        auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
        auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
            return nullptr;
        }
        const auto* sec = IMAGE_FIRST_SECTION(nt);
        const std::size_t minRun = kStubSize + 8 + 15;
        for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
            if (std::memcmp(sec->Name, ".text", 5) != 0) continue;
            const std::uintptr_t lo = base + sec->VirtualAddress;
            const std::uintptr_t hi = lo + sec->Misc.VirtualSize;
            std::uintptr_t p = (from > lo && from + minRun < hi) ? from : lo;
            for (; p + minRun < hi; ++p) {
                if (*reinterpret_cast<const std::uint8_t*>(p) != 0xCC) continue;
                std::size_t n = 0;
                while (p + n < hi && *reinterpret_cast<const std::uint8_t*>(p + n) == 0xCC) ++n;
                if (n >= minRun) {
                    // Leave the first eight int3s alone; they can belong to the function before.
                    const std::uintptr_t start = p + 8 + ((16 - ((p + 8) & 15)) & 15);
                    if (start + kStubSize <= p + n) return reinterpret_cast<std::uint8_t*>(start);
                }
                p += n;
            }
        }
        return nullptr;
    }

    bool WriteRel32(std::int32_t rel) {
        // The rel32 starts on an 8-byte boundary: swap it in with one atomic
        // 8-byte write so the game thread never sees half of it.
        auto* q = reinterpret_cast<volatile LONG64*>(site_ + 1);
        if ((reinterpret_cast<std::uintptr_t>(q) & 7) != 0) return false;
        DWORD old = 0;
        if (!VirtualProtect(site_, 16, PAGE_EXECUTE_READWRITE, &old)) return false;
        for (;;) {
            const LONG64 cur = *q;
            const LONG64 next = (cur & ~static_cast<LONG64>(0xFFFFFFFF)) | static_cast<std::uint32_t>(rel);
            if (InterlockedCompareExchange64(const_cast<LONG64*>(q), next, cur) == cur) break;
        }
        VirtualProtect(site_, 16, siteProtect_ ? siteProtect_ : old, &old);
        FlushInstructionCache(GetCurrentProcess(), site_, 16);
        return true;
    }

    void RestoreCave() {
        if (!cave_) return;
        DWORD old = 0;
        if (VirtualProtect(cave_, kStubSize, PAGE_EXECUTE_READWRITE, &old)) {
            std::memcpy(cave_, caveOriginal_, kStubSize);
            VirtualProtect(cave_, kStubSize, caveProtect_ ? caveProtect_ : old, &old);
            FlushInstructionCache(GetCurrentProcess(), cave_, kStubSize);
        }
    }

    bool patched_ = false;
    std::uint8_t* site_ = nullptr;
    std::uint8_t* cave_ = nullptr;
    std::int32_t originalRel_ = 0;
    DWORD siteProtect_ = 0;
    DWORD caveProtect_ = 0;
    std::uint8_t caveOriginal_[kStubSize] = {};
    char error_[160] = {};
};

}  // namespace fp
