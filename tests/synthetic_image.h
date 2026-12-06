// A synthetic PE image with the real 1.0.2.1 RVAs and the same call shape as
// the game, for the offline tests. No game code is used.
#pragma once

#include <windows.h>

#include <cstdint>
#include <cstring>

namespace synth {

inline constexpr std::size_t kImageSize = 0x4300000;
inline constexpr std::uintptr_t kTextVa = 0x1000;
inline constexpr std::uintptr_t kTargetOff = 0xAA00F0;  // camera update
inline constexpr std::uintptr_t kSiteOff = 0x4224457;    // the call to it
inline constexpr std::uintptr_t kCaveOff = 0x4225000;    // int3 padding
inline constexpr std::size_t kCaveLen = 0x40;

inline std::uint8_t* Build() {
    auto* base = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, kImageSize, MEM_COMMIT | MEM_RESERVE,
                                                         PAGE_EXECUTE_READWRITE));
    if (!base) return nullptr;
    std::memset(base, 0, kImageSize);

    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    auto* sec = IMAGE_FIRST_SECTION(nt);
    std::memcpy(sec->Name, ".text", 6);
    sec->VirtualAddress = static_cast<DWORD>(kTextVa);
    sec->Misc.VirtualSize = static_cast<DWORD>(kImageSize - kTextVa);

    std::memset(base + kTextVa, 0x90, kImageSize - kTextVa);  // NOPs, executable
    std::memset(base + kCaveOff, 0xCC, kCaveLen);             // the only int3 run

    auto* target = base + kTargetOff;
    static const std::uint8_t prologue[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE};
    std::memcpy(target, prologue, sizeof(prologue));
    static const std::uint8_t tail[] = {0x48, 0x83, 0xC4, 0x20, 0x5B, 0x5F, 0x5E, 0xC3};
    std::memcpy(target + sizeof(prologue), tail, sizeof(tail));

    auto* site = base + kSiteOff;
    site[0] = 0xE8;
    const std::int32_t rel = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(target) -
                                                       (reinterpret_cast<std::uintptr_t>(site) + 5));
    std::memcpy(site + 1, &rel, 4);
    site[5] = 0xC3;  // the caller returns
    return base;
}

inline void CallSite(std::uint8_t* base, void* object) {
    using Fn = void (*)(void*);
    reinterpret_cast<Fn>(base + kSiteOff)(object);
}

}  // namespace synth
