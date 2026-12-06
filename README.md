# First Person Mod for GTA VI

Version **0.1.1**

A ViceHook plugin that enables GTA VI's hidden first-person camera on the Xbox
Series build `1.0.2.1` (PE timestamp `1794606036`) running under VIctory.

The game already has the camera; it is just not exposed to the player. This
plugin flips the game's own view mode, so it uses the real first-person camera,
not a detached camera or the phone-glitch camera.

## Features

- **F7** toggles first person on and off; the state is saved to
  `first_person.ini`.
- Works on foot and in vehicles.
- Drops to third person while eating, drinking or smoking.
- Drops to third person for the wardrobe and clothing-shop UI.
- Drops to third person for bed/rest sequences.
- Drops to third person while a melee weapon or firearm is drawn.
  Sniper scopes and binoculars keep their native first-person view.
- Lets the game's repeated third-person camera requests win, with a short
  fallback window.
- Leaves gym devices in first person.

## Requirements

- GTA VI Xbox Series build `1.0.2.1`, PE timestamp `1794606036`.
- VIctory with [ViceHook](https://github.com/0x000NULL/vicehook). Install
  ViceHook by following its [README](https://github.com/0x000NULL/vicehook#readme).
- The ViceHook SDK headers, and `ViceHook.dll` for linking.
- MinGW-w64 to build on Linux, or Visual Studio/MSVC to build on Windows.

The plugin checks the game build and the patched call-site bytes. On any other
build it logs a message and does nothing.

## Install

Build the plugin, then copy it beside `ViceHook.dll`:

```sh
export VICEHOOK_SDK_INC=/path/to/vicehook/sdk/inc
export VICEHOOK_MODS=/path/to/game/mods
./build.sh install
```

The mods folder should end up with:

```text
first_person.asi
first_person.ini   # written on first start
```

Start the game normally, or press **Insert** to reload ViceHook plugins. The
log is `ViceHook.log` next to the plugin; look for lines starting with
`first_person:`.

A prebuilt `first_person.asi` from the GitHub release can be copied into the
same folder without any build step.

## Configuration

The plugin reads `first_person.ini` once at load. Edit it and press **Insert**
to reload, or toggle with F7 (which saves `enabled`).

```ini
[first_person]
enabled=1             ; start with first person on
in_vehicles=1         ; 1 = first person in vehicles too
first_person_value=2  ; the camera enum's first-person value
toggle_key=118        ; F7 (VK_F7); F6 is VIctory's mouse lock

[third_person]
items=1               ; food, drink, smoking
input_exclusive=1     ; wardrobe and clothing-shop UI
rest_sequence=1       ; bed and rest sequences
weapons=1             ; drawn melee weapons and firearms
repeated_requests=1   ; let the game's third-person requests win
```

Set any fallback to `0` to keep first person in that situation. The weapon
fallback applies only on foot and only while the weapon is drawn; holstered
weapons stay in first person. Snipers and binoculars are always exempt so the
native scope view keeps working.

The plugin writes a full default `first_person.ini` the first time it runs.
`first_person.ini.example` in this repository shows the same defaults.

## Build

MinGW-w64 on Linux:

```sh
export VICEHOOK_SDK_INC=/path/to/vicehook/sdk/inc
export VICEHOOK_MODS=/path/to/game/mods

./build.sh              # build only
./build.sh install      # build and copy to the mods folder
./build.sh test         # camera-capture test on a synthetic image
./build.sh scripttest   # plugin script test with a stand-in ViceHook
./build.sh real         # patch test on a private copy of the game image
```

`GAME_EXE=/path/to/game_scarlett_master.exe ./build.sh real` selects the game
image for the real-image test. `CXX`, `CC` and `WINE_BIN` override the
toolchain and Wine binary.

Visual Studio / MSVC:

```powershell
cmake -S . -B build -A x64 -DVICEHOOK_ROOT=<folder with sdk/inc and ViceHook.lib>
cmake --build build --config Release
```

## Tests

`./build.sh test` builds a synthetic PE image with the real RVAs and checks that
the camera call is redirected and restored correctly.

`./build.sh scripttest` loads the real plugin against a stand-in
`ViceHook.dll`, starts its script, checks that first person asks for view mode
`2`, that F7 releases it, and that F7 re-enables it.

`./build.sh real` maps a private copy of the supplied game image, installs the
capture on the real call site and cave, then uninstalls and verifies both are
restored. No game code runs.

`tools/check_game.py` checks a dump for the exact bytes this build expects:

```sh
python3 tools/check_game.py game_scarlett_master.exe
```

## How it works

The camera controller keeps:

| Offset | Meaning |
|---|---|
| `+0x98` | current view mode (`0` = third person, `2` = first person) |
| `+0xA8` | requested view mode (`-1` = none) |

The update function at RVA `0xAA00F0` moves the current mode toward the
requested one. The plugin redirects the one direct call to that function at RVA
`0x4224457` through a stub in `int3` padding, records the controller pointer,
and writes `2` to the requested-mode field while first person is on.

The wardrobe signal hooks the game's `SET_INPUT_EXCLUSIVE` native handler:
the wardrobe and clothing-shop UI call it continuously; the gym does not.

The rest check compares the head bone's height with the entity root. A lying
pose is only accepted while the player is still and not jumping, falling,
vaulting, climbing, swimming, ragdolling, dodging, combat-rolling,
crouching/stealthing or in combat. The height band is 0.12-0.32, and the pose
must hold for 800 ms before entering and 1000 ms before leaving, so traversal
and stealth transitions do not flip the camera.

## Limitations

- One game build only: `1794606036`. Other builds are detected and left alone.
- No FOV or aim override; this only flips the view mode.
- The plugin patches game code and reads game memory. Use offline story mode.
- First person in vehicles is a config option because the camera behaviour can
  differ between vehicles.
- Bed/rest third person exists because the game skips some bed sequences in
  first person. Set `rest_sequence=0` to keep first person while lying, at the
  risk of those sequences being skipped.

## Third-party code

`third_party/minhook` is MinHook v1.3.3 (BSD 2-clause). It is used to hook the
`SET_INPUT_EXCLUSIVE` native handler for the wardrobe/clothing signal.

## Credits

- [ViceHook](https://github.com/0x000NULL/vicehook) by 0x000NULL, the mod
  loader and SDK this plugin targets.
- The camera mechanism and the RVA/offset facts come from
  `ChuangHoward902/first_person_native` (MIT) and the camera research it credits
  to ZiZc3. No code is copied from those projects.

Created with AI agent assistance: OpenCode with DeepSeek V4.1 Flash.

## License

MIT. See [LICENSE](LICENSE).
