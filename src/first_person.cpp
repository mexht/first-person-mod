// first_person.asi - ViceHook plugin: the game's own hidden first-person view.
//
// GTA VI (Xbox Series build 1.0.2.1, PE timestamp 1794606036) has a first-person
// camera that it never exposes to the player. The camera controller keeps its
// current view mode at +0x98 (2 = first person) and moves toward the requested
// mode at +0xA8 in its update function at RVA 0xAA00F0.
//
// This plugin captures the camera controller by redirecting the one direct call
// to that update function (RVA 0x4224457) through a tiny stub in int3 padding.
// While first person is on it writes 2 to the requested-mode field each frame,
// so the game's own camera switching logic does the rest. It does not add a
// camera and does not use the phone-glitch camera.
//
// The plugin drops to third person for item interactions (food, drink,
// smoking), the wardrobe/clothing UI, bed/rest sequences, and drawn melee
// weapons or firearms. Snipers and binoculars keep their native first-person
// optic view; gym devices stay in first person.
//
// The mechanism is the one first_person_native (SHVI) uses; this is a ViceHook
// implementation. Config: first_person.ini next to the plugin.
//
// F7 toggles first person. F6 is VIctory's mouse-lock key. The state is saved
// to the ini.

#include <windows.h>

#include "main.h"
#include "natives.h"
#include "camera_capture.h"
#include "consumables.h"
#include "MinHook.h"

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iterator>

namespace {

constexpr uint32_t kKnownBuild = 1794606036;
constexpr const char* kVersion = "0.1.1";
constexpr std::size_t kOffMode = 0x98;       // current view mode (2 = first person)
constexpr std::size_t kOffRequested = 0xA8;  // requested view mode (-1 = none)
constexpr std::int32_t kModeFirstPerson = 2;

// Item interaction natives (ids from the 1.0.2.1 native table; not in the SDK headers).
constexpr std::uint64_t kNativeRunningItemInteraction = 0x0742F4121381B7F0ull;  // (ped, BOOL)
constexpr std::uint64_t kNativeItemInteractionItem = 0x442FF77C7FBBDA3Bull;   // (ped, INT) -> int
constexpr std::uint64_t kNativeItemInteractionProp = 0x58EB2497FA5FEFF1ull;   // (ped, INT) -> Entity
constexpr std::uintptr_t kRvaSetInputExclusive = 0x4BD72C0;                     // PAD native handler
constexpr std::int32_t kHeadBoneId = 21030;                                     // GTA VI bone tag (head)
constexpr std::uint64_t kNativeCurrentHeldWeapon = 0xA8FED2547BDA3A0Full;      // (ped) -> Hash
constexpr std::uint64_t kNativeUnarmedWeapon = 0x12D191DEF700EF66ull;           // (ped) -> Hash
constexpr std::uint64_t kNativeWeaponHolstered = 0x272EFAD142263DCAull;         // (ped) -> BOOL
constexpr std::uint64_t kNativeWeaponIsSniper = 0x7BFB8D1A95299AB7ull;          // (hash) -> BOOL
constexpr std::uint64_t kNativeWeaponIsGun = 0x114246A28FA41D68ull;             // (hash) -> BOOL
constexpr std::uint64_t kNativeWeaponIsMelee = 0x2BDFBF256A6C7C23ull;           // (hash) -> BOOL

constexpr wchar_t kIniName[] = L"first_person.ini";
constexpr wchar_t kIniSection[] = L"first_person";
constexpr wchar_t kThirdPersonSection[] = L"third_person";

fp::CameraCapture g_capture;

// Script/key thread only.
struct Config {
    bool enabled = true;
    bool inVehicles = true;
    std::int32_t firstPersonValue = kModeFirstPerson;
    // F6/F2/backtick are VIctory's mouse-lock keys. F7 is free in VIctory's
    // default controls; the value is configurable for the game's own bindings.
    DWORD toggleKey = VK_F7;
    bool thirdPersonItems = true;           // food, drink, smoking, ... while used/held
    bool thirdPersonInputExclusive = true;  // wardrobe/clothing-shop UI sets input exclusive
    bool thirdPersonRestSequence = true;    // let rest/bed sequences run in third person
    bool thirdPersonWeapons = true;         // melee and firearms (snipers keep their scope)
    bool thirdPersonRepeated = true;        // let the game's repeated third-person requests win
};
Config g_config;
volatile bool g_toggleRequested = false;

bool g_holding = false;
std::int32_t g_savedRequest = -1;
std::int32_t g_lastMode = -99;
std::uintptr_t g_lastCamera = 0;
int g_lastSuspendKind = 0;
int g_thirdPersonRequests = 0;
ULONGLONG g_lastThirdPersonRequest = 0;
ULONGLONG g_forceThirdPersonUntil = 0;

void Log(const char* fmt, ...);

using NativeHandler = void (*)(void*);
NativeHandler g_originalSetInputExclusive = nullptr;
volatile ULONGLONG g_lastInputExclusive = 0;
bool g_inputHookInstalled = false;
void* g_inputHookTarget = nullptr;

void DetourSetInputExclusive(void* context) {
    g_lastInputExclusive = GetTickCount64();
    if (g_originalSetInputExclusive) g_originalSetInputExclusive(context);
}

bool InstallInputHook(std::uintptr_t base) {
    const MH_STATUS init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) {
        Log("first_person: MinHook init failed (%d); wardrobe UI detection off", static_cast<int>(init));
        return false;
    }
    void* target = reinterpret_cast<void*>(base + kRvaSetInputExclusive);
    g_inputHookTarget = target;
    const MH_STATUS create = MH_CreateHook(target, reinterpret_cast<void*>(&DetourSetInputExclusive),
                                           reinterpret_cast<void**>(&g_originalSetInputExclusive));
    if (create != MH_OK) {
        Log("first_person: SET_INPUT_EXCLUSIVE hook failed (%d); wardrobe UI detection off",
            static_cast<int>(create));
        return false;
    }
    const MH_STATUS enable = MH_EnableHook(target);
    if (enable != MH_OK) {
        MH_RemoveHook(target);
        Log("first_person: SET_INPUT_EXCLUSIVE hook enable failed (%d); wardrobe UI detection off",
            static_cast<int>(enable));
        return false;
    }
    g_inputHookInstalled = true;
    Log("first_person: wardrobe/clothing detection ready");
    return true;
}

void UninstallInputHook() {
    if (!g_inputHookInstalled) return;
    g_inputHookInstalled = false;
    if (g_inputHookTarget) {
        MH_DisableHook(g_inputHookTarget);
        MH_RemoveHook(g_inputHookTarget);
        g_inputHookTarget = nullptr;
    }
    MH_Uninitialize();
    g_lastInputExclusive = 0;
}

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

void Log(const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    logLine(buf);
}

bool PluginIniPath(wchar_t* out, DWORD size) {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&PluginIniPath), &self)) {
        return false;
    }
    if (!GetModuleFileNameW(self, out, size)) return false;
    wchar_t* slash = std::wcsrchr(out, L'\\');
    if (!slash) slash = std::wcsrchr(out, L'/');
    if (!slash) return false;
    ++slash;
    if (static_cast<std::size_t>(out + size - slash) <= std::size(kIniName)) return false;
    std::wcscpy(slash, kIniName);
    return true;
}

void WriteIniInt(const wchar_t* path, const wchar_t* section, const wchar_t* key, int value) {
    wchar_t text[32];
    std::swprintf(text, std::size(text), L"%d", value);
    WritePrivateProfileStringW(section, key, text, path);
}

void SaveConfig(const wchar_t* ini) {
    WriteIniInt(ini, kIniSection, L"enabled", g_config.enabled ? 1 : 0);
    WriteIniInt(ini, kIniSection, L"in_vehicles", g_config.inVehicles ? 1 : 0);
    WriteIniInt(ini, kIniSection, L"first_person_value", g_config.firstPersonValue);
    WriteIniInt(ini, kIniSection, L"toggle_key", static_cast<int>(g_config.toggleKey));
    WriteIniInt(ini, kThirdPersonSection, L"items", g_config.thirdPersonItems ? 1 : 0);
    WriteIniInt(ini, kThirdPersonSection, L"input_exclusive", g_config.thirdPersonInputExclusive ? 1 : 0);
    WriteIniInt(ini, kThirdPersonSection, L"rest_sequence", g_config.thirdPersonRestSequence ? 1 : 0);
    WriteIniInt(ini, kThirdPersonSection, L"weapons", g_config.thirdPersonWeapons ? 1 : 0);
    WriteIniInt(ini, kThirdPersonSection, L"repeated_requests", g_config.thirdPersonRepeated ? 1 : 0);
}

void LoadConfig(const wchar_t* ini) {
    if (GetFileAttributesW(ini) == INVALID_FILE_ATTRIBUTES) {
        g_config = Config{};
        SaveConfig(ini);
        Log("first_person: wrote the default config next to the plugin");
        return;
    }
    g_config.enabled = GetPrivateProfileIntW(kIniSection, L"enabled", 1, ini) != 0;
    g_config.inVehicles = GetPrivateProfileIntW(kIniSection, L"in_vehicles", 1, ini) != 0;
    const int value = GetPrivateProfileIntW(kIniSection, L"first_person_value", kModeFirstPerson, ini);
    g_config.firstPersonValue = (value >= 0 && value <= 255) ? value : kModeFirstPerson;
    const int key = GetPrivateProfileIntW(kIniSection, L"toggle_key", VK_F7, ini);
    g_config.toggleKey = (key > 0 && key < 256) ? static_cast<DWORD>(key) : VK_F7;
    g_config.thirdPersonItems = GetPrivateProfileIntW(kThirdPersonSection, L"items", 1, ini) != 0;
    g_config.thirdPersonInputExclusive =
        GetPrivateProfileIntW(kThirdPersonSection, L"input_exclusive", 1, ini) != 0;
    g_config.thirdPersonRestSequence =
        GetPrivateProfileIntW(kThirdPersonSection, L"rest_sequence", 1, ini) != 0;
    g_config.thirdPersonWeapons = GetPrivateProfileIntW(kThirdPersonSection, L"weapons", 1, ini) != 0;
    g_config.thirdPersonRepeated =
        GetPrivateProfileIntW(kThirdPersonSection, L"repeated_requests", 1, ini) != 0;
}

const char* KeyName(DWORD key) {
    switch (key) {
    case VK_F1: return "F1";
    case VK_F2: return "F2";
    case VK_F3: return "F3";
    case VK_F4: return "F4";
    case VK_F5: return "F5";
    case VK_F6: return "F6";
    case VK_F7: return "F7";
    case VK_F8: return "F8";
    case VK_F9: return "F9";
    case VK_F10: return "F10";
    case VK_F11: return "F11";
    case VK_F12: return "F12";
    default: return "the configured key";
    }
}

bool Readable(const void* address, std::size_t size) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(address, &mbi, sizeof(mbi)) != sizeof(mbi)) return false;
    if (mbi.State != MEM_COMMIT) return false;
    if (mbi.RegionSize < size) return false;
    const DWORD prot = mbi.Protect & 0xFF;
    return prot == PAGE_READONLY || prot == PAGE_READWRITE || prot == PAGE_WRITECOPY || prot == PAGE_EXECUTE_READ ||
           prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY;
}

bool OnFoot(Entity ped) {
    if (!ped.valid()) return false;
    return PED::IS_PED_IN_ANY_VEHICLE(ped, FALSE, FALSE, FALSE) == FALSE;
}

// A consumable is active if its item interaction is running or its prop is
// still registered in one of the interaction slots ("while holding").
// True while the ped is in a jump, fall, vault, climb, ragdoll, swim, dodge,
// combat roll, crouch/stealth or combat state. Those animations tuck the head
// toward the root and would otherwise look like a lying pose, flipping the
// camera every few frames.
bool TraversalPose(Entity ped) {
    if (!ped.valid()) return true;
    return PED::IS_PED_JUMPING(ped) || PED::IS_PED_FALLING(ped) || PED::IS_PED_FALLING_OVER(ped) ||
           PED::IS_PED_VAULTING(ped) || PED::IS_PED_CLIMBING(ped) ||
           vh::invoke<BOOL>(0x4972AD4AA69BCBDBull, ped) ||  // _IS_PED_CLIMBING_LADDER
           PED::IS_PED_IN_PARACHUTE_FREE_FALL(ped) || PED::IS_PED_RAGDOLL(ped) ||
           PED::IS_PED_SWIMMING(ped) || PED::IS_PED_DIVING(ped) ||
           PED::IS_PED_SWIMMING_UNDER_WATER(ped) || PED::IS_PED_DUCKING(ped) ||
           PED::GET_PED_IS_DOING_COMBAT_ROLL(ped) || TASK::IS_PED_RUNNING(ped) ||
           TASK::IS_PED_SPRINTING(ped) || TASK::IS_PED_WALKING(ped) ||
           PED::IS_PED_IN_COMBAT(ped, Entity{});
}

// The game's own scripts use the small GTA VI bone tag 21030 for a point on
// the player (aim/effect height). Compare it with the entity root instead of
// the old GTA V SKEL_* hashes, which GTA VI's GET_PED_BONE_INDEX resolved to
// bone 0 for both head and pelvis (so the old check was true everywhere).
bool RestPose(Entity ped) {
    if (!ped.valid()) return false;
    const Vector3 head = PED::GET_PED_BONE_COORDS(ped, kHeadBoneId, Vector3{});
    const Vector3 root = ENTITY::GET_ENTITY_COORDS(ped, TRUE);
    const float height = head.z - root.z;
    // A valid head bone is clearly above the root when standing (~0.6-1.0 m)
    // and close to it when lying (~0.2-0.3 m). The bounds reject both the
    // all-zero result when the bone is unavailable and the dips from stairs,
    // landings, crouching and traversal animations.
    return height > 0.12f && height < 0.32f;
}

// The current held weapon, 0 when the ped is unarmed or no weapon is out.
Hash HeldWeapon(Entity ped) {
    if (!ped.valid()) return 0;
    const Hash weapon = WEAPON::_GET_PED_CURRENT_HELD_WEAPON(ped);
    if (!weapon) return 0;
    if (weapon == WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(ped)) return 0;
    if (WEAPON::_IS_PED_CURRENT_WEAPON_HOLSTERED(ped)) return 0;
    return weapon;
}

// Melee and firearms go third person. Snipers and binoculars keep first person
// because the game's native optic/scope view is already first person.
bool WeaponNeedsThirdPerson(Hash weapon) {
    if (!weapon) return false;
    if (WEAPON::_IS_WEAPON_SNIPER(weapon) || WEAPON::_IS_WEAPON_BINOCULARS(weapon)) return false;
    return WEAPON::IS_WEAPON_A_GUN(weapon) || WEAPON::IS_WEAPON_MELEE_WEAPON(weapon);
}

const fp::ConsumableItem* HeldConsumable(Entity ped) {
    if (!ped.valid()) return nullptr;
    const int item = vh::invoke<int>(kNativeItemInteractionItem, ped, 1);
    if (item == 0) return nullptr;
    const fp::ConsumableItem* consumable = fp::FindConsumable(static_cast<std::uint32_t>(item));
    if (!consumable) return nullptr;
    if (vh::invoke<BOOL>(kNativeRunningItemInteraction, ped, 0)) return consumable;
    for (int index = 0; index < 3; ++index) {
        if (vh::invoke<Entity>(kNativeItemInteractionProp, ped, index).valid()) return consumable;
    }
    return nullptr;
}

void OnKey(DWORD key, WORD repeats, BYTE scanCode, BOOL isExtended, BOOL isWithAlt, BOOL wasDownBefore, BOOL isUpNow) {
    (void)repeats;
    (void)scanCode;
    (void)isExtended;
    (void)isWithAlt;
    if (isUpNow || wasDownBefore) return;
    if (key == g_config.toggleKey) g_toggleRequested = true;
}

void ScriptMain() {
    const auto base = reinterpret_cast<std::uintptr_t>(getGameBase());
    if (!base) {
        Log("first_person: game image not found; plugin idle");
        for (;;) WAIT(1000);
    }

    const uint32_t build = getGameVersion();
    if (build != kKnownBuild) {
        Log("first_person: made for build %u, the game is %u; not touching it", kKnownBuild, build);
        showNotification("First person: unsupported game build");
        for (;;) WAIT(1000);
    }

    wchar_t ini[MAX_PATH]{};
    if (!PluginIniPath(ini, MAX_PATH)) {
        Log("first_person: could not find the plugin path; using defaults");
        ini[0] = 0;
    } else {
        LoadConfig(ini);
    }

    if (!g_capture.Install(base)) {
        Log("first_person: %s; nothing changed", g_capture.error());
        showNotification("First person: game code does not match");
        for (;;) WAIT(1000);
    }
    if (g_config.thirdPersonInputExclusive) InstallInputHook(base);

    keyboardHandlerRegister(OnKey);
    Log("first_person: ready v%s (%s, enabled=%d, in_vehicles=%d, value=%d, "
        "items=%d, wardrobe=%d, rest=%d, weapons=%d, repeated=%d)%s%s",
        kVersion, KeyName(g_config.toggleKey), g_config.enabled, g_config.inVehicles,
        g_config.firstPersonValue, g_config.thirdPersonItems, g_config.thirdPersonInputExclusive,
        g_config.thirdPersonRestSequence, g_config.thirdPersonWeapons, g_config.thirdPersonRepeated,
        g_config.toggleKey == VK_F6 ? ", but F6 is VIctory's mouse lock; set toggle_key=118 for F7" : "",
        ini[0] ? "" : ", config not loaded from disk");

    bool lastRestPose = false;
    ULONGLONG restSince = 0;
    ULONGLONG notRestSince = 0;
    for (;;) {
        if (g_toggleRequested) {
            g_toggleRequested = false;
            g_config.enabled = !g_config.enabled;
            g_forceThirdPersonUntil = 0;
            g_thirdPersonRequests = 0;
            if (ini[0]) SaveConfig(ini);
            Log("first_person: %s (%s)", g_config.enabled ? "ON" : "OFF", KeyName(g_config.toggleKey));
            showNotification(g_config.enabled ? "First person: ON" : "First person: OFF");
        }

        const Entity ped = PLAYER::PLAYER_PED_ID();
        const ULONGLONG now = GetTickCount64();
        int suspendKind = 0;
        const char* suspendName = nullptr;
        std::uint32_t suspendWeapon = 0;
        const bool rawRest = g_config.thirdPersonRestSequence && ped.valid() && OnFoot(ped) &&
                              TASK::IS_PED_STILL(ped) && !TraversalPose(ped) && RestPose(ped);
        bool restPose = lastRestPose;
        if (rawRest) {
            if (restSince == 0) restSince = now;
            notRestSince = 0;
            if (now - restSince >= 800) restPose = true;
        } else {
            restSince = 0;
            if (notRestSince == 0) notRestSince = now;
            if (now - notRestSince >= 1000) restPose = false;
        }
        if (restPose != lastRestPose) {
            Log("first_person: %s", restPose ? "rest/bed pose: third person" : "leaving rest/bed pose");
            lastRestPose = restPose;
        }
        if (ped.valid()) {
            if (restPose) suspendKind = 11;
            if (suspendKind == 0 && g_config.thirdPersonItems) {
                if (const fp::ConsumableItem* item = HeldConsumable(ped)) {
                    suspendKind = 1;
                    suspendName = item->name;
                }
            }
            if (suspendKind == 0 && g_config.thirdPersonWeapons && OnFoot(ped)) {
                const Hash weapon = HeldWeapon(ped);
                if (WeaponNeedsThirdPerson(weapon)) {
                    suspendKind = 12;
                    suspendWeapon = static_cast<std::uint32_t>(weapon);
                }
            }
            if (suspendKind == 0 && g_config.thirdPersonInputExclusive && g_lastInputExclusive != 0 &&
                now - g_lastInputExclusive < 1500) {
                suspendKind = 9;
            }
        }
        if (suspendKind != g_lastSuspendKind) {
            switch (suspendKind) {
            case 1: Log("first_person: third person while using/holding %s", suspendName); break;
            case 9: Log("first_person: third person during the wardrobe/clothing UI"); break;
            case 11: Log("first_person: third person while resting (bed/rest sequence)"); break;
            case 12: Log("first_person: third person while a weapon is drawn (0x%08X)", suspendWeapon); break;
            default: Log("first_person: first person resumed"); break;
            }
            g_lastSuspendKind = suspendKind;
        }

        const std::uintptr_t camera = g_capture.camera;
        if (camera) {
            if (camera != g_lastCamera) {
                Log("first_person: camera object %p", reinterpret_cast<void*>(camera));
                g_lastCamera = camera;
                g_lastMode = -99;
            }
            const bool readable = (camera & 7) == 0 && Readable(reinterpret_cast<const void*>(camera + kOffMode), 4) &&
                                  Readable(reinterpret_cast<const void*>(camera + kOffRequested), 4);
            if (!readable) {
                // The object went away between camera updates. Wait for the next one.
                g_holding = false;
            } else {
                volatile std::int32_t* const requested =
                    reinterpret_cast<volatile std::int32_t*>(camera + kOffRequested);
                const std::int32_t current = *reinterpret_cast<volatile std::int32_t*>(camera + kOffMode);
                const std::int32_t wasRequested = *requested;
                if (current != g_lastMode) {
                    Log("first_person: view mode %d, requested %d", current, wasRequested);
                    g_lastMode = current;
                }
                if (current >= -1 && current <= 8 && wasRequested >= -1 && wasRequested <= 8) {
                    if (now < g_forceThirdPersonUntil && current == g_config.firstPersonValue &&
                        wasRequested == g_config.firstPersonValue) {
                        g_forceThirdPersonUntil = 0;
                        Log("first_person: game returned to first person");
                    }
                    if (g_config.thirdPersonRepeated && suspendKind == 0 && g_holding && wasRequested == 0) {
                        if (now - g_lastThirdPersonRequest < 2000) {
                            ++g_thirdPersonRequests;
                        } else {
                            g_thirdPersonRequests = 1;
                            Log("first_person: game requests third person (current %d)", current);
                        }
                        g_lastThirdPersonRequest = now;
                        if (g_thirdPersonRequests >= 2) {
                            g_thirdPersonRequests = 0;
                            g_forceThirdPersonUntil = now + 5000;
                            Log("first_person: allowing the game's third-person view for 5 s");
                        }
                    }
                    const bool forcedThirdPerson =
                        g_config.thirdPersonRepeated && now < g_forceThirdPersonUntil;
                    if (g_forceThirdPersonUntil != 0 && !forcedThirdPerson) {
                        g_forceThirdPersonUntil = 0;
                        Log("first_person: third-person override ended");
                    }
                    const bool want = g_config.enabled && suspendKind == 0 && !forcedThirdPerson &&
                                      (g_config.inVehicles || OnFoot(ped));
                    if (want) {
                        if (!g_holding) {
                            g_savedRequest = wasRequested;
                            g_holding = true;
                            Log("first_person: holding (saved request %d)", g_savedRequest);
                        }
                        if (wasRequested != g_config.firstPersonValue) *requested = g_config.firstPersonValue;
                    } else if (g_holding) {
                        // -1 means "no request": the update function then leaves
                        // the current mode alone, so a first-person camera would
                        // stay on. Ask for 0 (third person) instead. A saved
                        // request of 2 (hot reload while first person is on) is
                        // also not a way back.
                        const std::int32_t restore =
                            (g_savedRequest < 0 || g_savedRequest == g_config.firstPersonValue) ? 0 : g_savedRequest;
                        *requested = restore;
                        g_holding = false;
                        Log("first_person: released (request %d)", restore);
                    }
                }
            }
        }
        WAIT(0);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        scriptRegister(module, ScriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        if (reserved) return TRUE;  // process is exiting: no reload to prepare for
        keyboardHandlerUnregister(OnKey);
        scriptUnregister(module);
        UninstallInputHook();
        g_capture.Uninstall();
    }
    return TRUE;
}
