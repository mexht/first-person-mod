// A small stand-in for ViceHook.dll for tests/script_test.cpp: registers the
// plugin's script main, answers the two natives the plugin calls, and gives it
// a synthetic game base. It is not ViceHook.
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

using KeyboardHandler = void (*)(DWORD, WORD, BYTE, BOOL, BOOL, BOOL, BOOL);

void (*g_script)() = nullptr;
void* g_game_base = nullptr;
KeyboardHandler g_keyboard = nullptr;
std::uint64_t g_id = 0;
std::uint64_t g_ret[16] = {};

constexpr std::uint64_t kPlayerPedId = 0x6471F11FF69D8A77ull;

}  // namespace

extern "C" __declspec(dllexport) void scriptRegister(HMODULE, void (*main)()) { g_script = main; }
extern "C" __declspec(dllexport) void scriptUnregister(HMODULE) {}
extern "C" __declspec(dllexport) void scriptWait(DWORD ms) { Sleep(ms); }
extern "C" __declspec(dllexport) void keyboardHandlerRegister(KeyboardHandler handler) { g_keyboard = handler; }
extern "C" __declspec(dllexport) void keyboardHandlerUnregister(KeyboardHandler handler) {
    if (g_keyboard == handler) g_keyboard = nullptr;
}
extern "C" __declspec(dllexport) void logLine(const char* text) {
    std::printf("[ViceHook] %s\n", text);
    std::fflush(stdout);
}
extern "C" __declspec(dllexport) void showNotification(const char* text) {
    std::printf("[notification] %s\n", text);
    std::fflush(stdout);
}
extern "C" __declspec(dllexport) void* getGameBase() { return g_game_base; }
extern "C" __declspec(dllexport) std::uint32_t getGameVersion() { return 1794606036; }
extern "C" __declspec(dllexport) void nativeInit(std::uint64_t id) {
    g_id = id;
    std::memset(g_ret, 0, sizeof(g_ret));
}
extern "C" __declspec(dllexport) void nativePush64(std::uint64_t) {}
extern "C" __declspec(dllexport) std::uint64_t* nativeCall() {
    if (g_id == kPlayerPedId) {
        g_ret[0] = 1;  // a valid Entity (two cells)
        g_ret[1] = 1;
    }
    // Every other native answers 0, including IS_PED_IN_ANY_VEHICLE.
    return g_ret;
}

extern "C" __declspec(dllexport) void fake_set_game_base(void* base) { g_game_base = base; }
extern "C" __declspec(dllexport) void (*fake_script())(void) { return g_script; }
extern "C" __declspec(dllexport) KeyboardHandler fake_keyboard() { return g_keyboard; }

BOOL APIENTRY DllMain(HMODULE, DWORD, LPVOID) { return TRUE; }
