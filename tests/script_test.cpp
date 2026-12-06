// End-to-end test of the plugin script with a stand-in ViceHook.dll:
//   - the plugin installs the camera capture on a synthetic image,
//   - the camera call is invoked, the script sees the object and asks for view
//     mode 2,
//   - F7 releases it (request back to 0) and F7 again asks for 2.
//
//   wine script_test.exe <fake ViceHook.dll> <first_person.asi>
#include "synthetic_image.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

using KeyboardHandler = void (*)(DWORD, WORD, BYTE, BOOL, BOOL, BOOL, BOOL);
using ScriptFn = void (*)();
using GetScriptFn = ScriptFn (*)();

DWORD WINAPI ScriptThread(void* param) {
    reinterpret_cast<void (*)()>(param)();
    return 0;
}

template <class T>
T Export(HMODULE module, const char* name) {
    return reinterpret_cast<T>(GetProcAddress(module, name));
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 3) {
        std::printf("usage: script_test.exe <fake ViceHook.dll> <first_person.asi> [initial requested mode]\n");
        return 2;
    }
    const int initial_requested = argc > 3 ? std::atoi(argv[3]) : -1;

    wchar_t fake_path[MAX_PATH]{};
    wchar_t plugin_path[MAX_PATH]{};
    MultiByteToWideChar(CP_ACP, 0, argv[1], -1, fake_path, MAX_PATH);
    MultiByteToWideChar(CP_ACP, 0, argv[2], -1, plugin_path, MAX_PATH);

    // Enable the request-yield path and keep every other third-person check off,
    // so the test covers only the camera-controller behaviour.
    wchar_t ini_path[MAX_PATH]{};
    std::wcsncpy(ini_path, plugin_path, MAX_PATH - 1);
    wchar_t* slash = std::wcsrchr(ini_path, L'\\');
    if (slash) {
        std::wcscpy(slash + 1, L"first_person.ini");
        FILE* ini = _wfopen(ini_path, L"w");
        if (ini) {
            std::fputs("[first_person]\nenabled=1\nin_vehicles=1\nfirst_person_value=2\ntoggle_key=118\n"
                       "[third_person]\nitems=0\ninput_exclusive=0\nrest_sequence=0\nweapons=0\n"
                       "repeated_requests=1\n",
                       ini);
            std::fclose(ini);
        }
    }

    HMODULE fake = LoadLibraryW(fake_path);
    Check(fake != nullptr, "fake ViceHook.dll loaded");
    if (!fake) return 2;

    std::uint8_t* const image = synth::Build();
    Check(image != nullptr, "synthetic game image built");
    if (!image) return 2;

    auto set_base = Export<void (*)(void*)>(fake, "fake_set_game_base");
    auto get_script = Export<GetScriptFn>(fake, "fake_script");
    auto get_keyboard = Export<KeyboardHandler (*)()>(fake, "fake_keyboard");
    Check(set_base && get_script && get_keyboard, "fake exports found");
    if (!set_base || !get_script || !get_keyboard) return 2;
    set_base(image);

    HMODULE plugin = LoadLibraryW(plugin_path);
    Check(plugin != nullptr, "first_person.asi loaded");
    if (!plugin) return 2;

    auto script = get_script();
    Check(script != nullptr, "plugin registered a script");
    if (!script) return 2;

    HANDLE thread = CreateThread(nullptr, 0, ScriptThread, reinterpret_cast<void*>(script), 0, nullptr);
    Check(thread != nullptr, "script thread started");
    if (!thread) return 2;
    Sleep(150);

    alignas(16) std::uint8_t object[0x200] = {};
    // -1 is the usual first-run request; 2 is the hot-reload-while-on case.
    *reinterpret_cast<volatile std::int32_t*>(object + 0x98) = initial_requested == 2 ? 2 : 0;
    *reinterpret_cast<volatile std::int32_t*>(object + 0xA8) = initial_requested;
    synth::CallSite(image, object);
    Sleep(200);
    Check(*reinterpret_cast<volatile std::int32_t*>(object + 0xA8) == 2,
          "script keeps view mode 2 while first person is on");

    // The wardrobe writes requested mode 0 every frame. Two such requests in
    // quick succession must make the plugin stop overriding them.
    *reinterpret_cast<volatile std::int32_t*>(object + 0xA8) = 0;
    Sleep(60);
    *reinterpret_cast<volatile std::int32_t*>(object + 0xA8) = 0;
    Sleep(150);
    Check(*reinterpret_cast<volatile std::int32_t*>(object + 0xA8) == 0,
          "two third-person requests make the script yield");

    // When the game asks for first person again, the plugin resumes at once
    // instead of waiting out the five-second window.
    *reinterpret_cast<volatile std::int32_t*>(object + 0x98) = 2;
    *reinterpret_cast<volatile std::int32_t*>(object + 0xA8) = 2;
    Sleep(100);
    Check(*reinterpret_cast<volatile std::int32_t*>(object + 0xA8) == 2,
          "script resumes first person when the game asks for it");

    auto keyboard = get_keyboard();
    Check(keyboard != nullptr, "plugin registered the F7 handler");
    if (keyboard) {
        keyboard(0x76, 1, 0, FALSE, FALSE, FALSE, FALSE);  // F7 down
        Sleep(200);
        Check(*reinterpret_cast<volatile std::int32_t*>(object + 0xA8) == 0,
              "F7 off asks for third person (0), not the saved -1/2");

        keyboard(0x76, 1, 0, FALSE, FALSE, FALSE, FALSE);  // F7 down again
        Sleep(200);
        Check(*reinterpret_cast<volatile std::int32_t*>(object + 0xA8) == 2,
              "F7 on asks for view mode 2 again");
    }

    std::printf("%s (%d failure(s))\n", g_failures ? "FAILED" : "OK", g_failures);
    // The plugin's script loop is still running; do not unload it.
    ExitProcess(g_failures ? 1 : 0);
}
