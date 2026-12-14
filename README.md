# LarpCity Manual Gears

## Overview

- Script-hook plugin (`ManualGears.asi`) for [LarpCity](https://github.com/larpcity/larp) that lets the driver select the gear of a car.
- Holds the selected gear with the game's own gear-range native (`VEHICLE::_SET_VEHICLE_MAXIMUM_AND_MINIMUM_GEAR`): highest and lowest allowed gear are set to the same number, so the gearbox stays there.
- No memory patching, no code hooks, no files of the game or of other mods changed.

## Features

- **Shift up / shift down / manual on-off** on keys or controller buttons. Defaults: Page Up, Page Down, End.
- **Controller buttons** (`PAD_A`, `PAD_RB`, d-pad, triggers, ...) read through the script hook, or XInput when the hook has no pad API. Several keys and buttons can share one action, and an action can need two or three held together (`PAD_RB+PAD_X`).
- **Real gearbox behaviour**: the car runs into the limiter in a low gear and bogs in a tall one; engine sound follows.
- **Reverse** as without the mod: stop, then hold the brake. Driving forwards again starts in 1st; a plain stop keeps the selected gear.
- **Overlay**: `MANUAL 3` in a separate layered window on top of the game (windowed or borderless mode); can be switched off.
- **Manual on/off is a mode**: it stays for every vehicle you enter until you press the key again. A vehicle you leave gets its automatic gearbox back.
- **Live settings**: `mods\ManualGears\ManualGears.ini` is re-read while the game runs.
- **Shared state for other mods**: the named mapping `Local\LarpManualGearsState` carries manual on/off, the selected gear and the gear count (`struct ManualGearsState` in [`src/ManualGears.cpp`](src/ManualGears.cpp)).

### Coexistence with other mods

- Runs under either script hook and never adds a second one (see the installer below).
- When both `mods\ManualGears.asi` and `bin\plugins\ManualGears.asi` are present, a named mutex keeps a single instance running.
- Does not hook the swap chain or `Present`; the overlay is its own window, so it does not interfere with HUD or overlay mods.
- **Key overlap**: the default keys are also bound by [GTA 6 Custom Radio Station](https://github.com/kunaiss/GTA-6-Custom-Radio-Station) (`End` next track, `Page Up` / `Page Down` source). The installer reports every key that the game's `controls.ini`, the radio mod's `radio.ini`, VISE or the Speedometer mod also use, and its key setup asks before taking one.
- The gear-range native acts on the vehicle the player drives; another mod that sets the same range on that vehicle would override it or be overridden.

## How to Install / Requirements

### Requirements

- LarpCity (the larp runner)
- One script hook, either [ViceHook](https://github.com/0x000NULL/vicehook) 0.9.0+ or [VISE](https://github.com/letilav0/VISE) 0.5.0+
- Verified in game with VISE 0.5.0 on game build Xbox Series 1.0.2.1. Not yet verified under ViceHook.

### Which download

Downloads are on the [Releases](https://github.com/Miatafreak-LC-Mods/LarpManualGears/releases) page. Button combinations (`PAD_RB+PAD_X`) are in the 1.0.3 beta there; the table lists the stable release.

| Option # | Download | Description |
|---|---|---|
| 1 | `LarpManualGears-1.0.2-installer.zip` | **Automatic install.** Detects your script hook, installs the mod for it, and adds ViceHook 0.9.0 only if you have no script hook at all. Can set the keys and controller buttons by pressing them.<br><br>Extract the zip and run `Install-LarpManualGears.cmd`. |
| 2 | `LarpManualGears-1.0.2.zip` | **Manual install.** Mod only; needs VISE (`bin\vise_core.dll`) or ViceHook (`mods\ViceHook.dll`) already installed. |

### Option 1: what the installer does

- Finds the LarpCity folder (or asks for it) and refuses to run while the game is open.
- Menu:
  - **Install**: installs the mod and asks three yes/no questions: use the default key bindings (No = press your own keys or controller buttons), start the game in manual mode, and show the on-screen overlay.
  - **Update**: newer files; an existing `ManualGears.ini` is kept as it is.
  - **Change keybindings**: asks you to press the key or controller button for shift up, shift down and manual on/off. Combinations (hold one, press another) and more than one binding per action are possible. It warns when the game or another mod already uses the one you pressed. Works while the game runs.
  - **Uninstall**: removes the mod's files; asks before deleting your settings. Script hooks are never removed.
- Script hook handling: VISE found, or ViceHook found: left as it is. Neither found: ViceHook 0.9.0 is added. A second script hook is never installed.
- Files: the plugin goes to `bin\plugins` for VISE and to `mods` for ViceHook; settings and readme go to `mods\ManualGears\`. Update moves settings from the older loose `mods\ManualGears.ini` into that folder.
- After installing it lists keys that something else also uses.
- Only copies files into the LarpCity folder: no downloads, no registry changes, no admin rights. It is a plain-text script; its source is [`installer/Install-LarpManualGears.cmd`](installer/Install-LarpManualGears.cmd).
- Command line: `/install "<LarpCity folder>" [/quiet]`, `/update "<LarpCity folder>" [/quiet]`, `/keys "<LarpCity folder>"`, `/uninstall "<LarpCity folder>" [/quiet]`.
- Windows may show a "Windows protected your PC" prompt for a downloaded script (More info > Run anyway). To avoid running a script, use option 2.

### Option 2: where the files go

- Extract the zip into the **LarpCity root folder**: the folder that contains `bin` and `mods` (commonly `%LOCALAPPDATA%\CNF-Larp-Community`). Resulting layout:

```
<LarpCity root>\
  bin\plugins\ManualGears.asi           the plugin, for VISE
  mods\ManualGears.asi                  the same plugin, for ViceHook (it loads plugins from beside ViceHook.dll)
  mods\ManualGears\README.txt
  mods\ManualGears\ManualGears.ini      settings; written by the plugin on first run
```

- Keep only the `.asi` that matches your script hook; with both present a named mutex still keeps a single instance running.

### Steps

1. Close the game.
2. Option 1: run `Install-LarpManualGears.cmd`. Option 2: extract the zip into the LarpCity root folder.
3. Launch the game, enter a car, press End for manual.

## Settings

`mods\ManualGears\ManualGears.ini`:

| Key | Default | Meaning |
|---|---|---|
| `enabled` | `1` | `0` switches the mod off |
| `start` | `auto` | the mode when the game starts: `auto` or `manual` |
| `key_up` / `key_down` | `PAGEUP` / `PAGEDOWN` | shift up / down |
| `key_toggle` | `END` | manual / automatic, for every vehicle until pressed again |
| `key_brake` | `S` | keyboard brake key (the left trigger always counts) |
| `overlay` | `on` | `off` hides the on-screen overlay |
| `text_x`, `text_y`, `text_size` | `0.02`, `0.03`, `0.028` | overlay position and text height, 0..1 of the game window |
| `notify` | `1` | message when manual goes on or off |
| `hide_combo` | `1` | in a combination, the later buttons do not reach the game (VISE only); `0` = the game sees every button |

- Key names: `PAGEUP PAGEDOWN END HOME INSERT DELETE UP DOWN LEFT RIGHT SPACE TAB PAUSE`, `F1`..`F24`, `NUM0`..`NUM9`, `NUMADD NUMSUBTRACT NUMMULTIPLY NUMDIVIDE`, `LBRACKET RBRACKET BACKSLASH SLASH COMMA PERIOD MINUS PLUS`, a letter or digit, or a virtual-key code such as `0x21`.
- Button names: `PAD_A PAD_B PAD_X PAD_Y PAD_LB PAD_RB PAD_LT PAD_RT PAD_UP PAD_DOWN PAD_LEFT PAD_RIGHT PAD_L3 PAD_R3 PAD_START PAD_BACK`.
- Several per action, separated by commas: `key_up=PAGEUP, PAD_RB`. `NONE` = nothing.
- Held together, joined with `+`: `key_up=PAD_RB+PAD_X` (hold RB, press X). Up to three keys or buttons per combination. When two actions are pressed at once, the one with more keys held wins, so `PAD_RB+PAD_X` and plain `PAD_X` can be bound to different actions.
- **Combinations and the game's own actions** (`hide_combo`): with `PAD_RB+PAD_Y`, while RB is held Y is hidden from the game, so it shifts without also leaving the vehicle. This uses the button mask of VISE's controller layer (`bin\xinput1_4.dll`) and has no effect under ViceHook alone. The first button of a combination and single-button bindings are not hidden.
- A single controller button keeps its function in the game. Extra paddles (Xbox Elite, back buttons) are not separate buttons: map the paddle to a keyboard key in the controller's own app and bind that key.

### Troubleshooting

- `bin\vise.log` (VISE) or `mods\ViceHook.log` (ViceHook): lines prefixed `ManualGears:` report start-up, the settings read, and every shift.
- No overlay: the game must run windowed or borderless.

## Upcoming Features

- Verification under ViceHook.
- Option to hide single-button bindings from the game as well.

## Building from Source

- Requires Visual Studio 2022 (C++, x64).
- Place the ViceHook SDK in `sdk\` (`sdk\inc\*.h`, `sdk\lib\ViceHook.lib`).
- `build.cmd` builds `build\ManualGears.asi`.
- `test\run.cmd` builds and runs the checks of the binding parser.
- `tools\package.ps1 -ViceHook <folder with ViceHook.dll and ViceHook-LICENSE.txt>` builds the release zips into `dist\`.

## License

MIT, see [LICENSE](LICENSE).
