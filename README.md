# Inventory Renamer

SKSE plugin for Skyrim Special Edition: rename the highlighted weapon, armour piece or jewellery in the
inventory with a hotkey (F2) or a controller button (left stick click). Works with SkyUI and the vanilla
inventory, on keyboard and controller. Download: Nexus Mods (Skyrim Special Edition).

- In-game rename box over the inventory; Enter / A saves, Esc / B cancels. An empty name (or the item's
  original name) restores the original.
- "Rename" hint in the inventory's bottom bar. In the vanilla UI, buttons the game has no icon for
  (D-pad, stick clicks, Start, Back) are drawn with the game's controller-button font.
- On a pile of identical items one copy is split off and named; an item that is already unique
  (equipped, tempered, enchanted, favourited) is renamed in place. Names use the game's own name data
  (as the enchanting table does) and are saved with the game.
- Optional MCM page (SkyUI + MCM Helper); otherwise settings are in `SKSE/Plugins/InventoryRenamer.ini`.
- Quest items, and items whose name a quest sets, can't be renamed.

Tested on runtime 1.7.104.

## Layout

| Path | What |
|---|---|
| `src/` | The plugin (`main.cpp` input and menus, `Rename.cpp` the rename itself, `Hint.cpp` bottom-bar hint, `GamePrompt.cpp` in-game box, `TextPrompt.cpp` Win32 fallback box, `Config.cpp` settings). |
| `data/SKSE/Plugins/InventoryRenamer.ini` | Shipped settings, with every option documented. |
| `data/InventoryRenamer.esp`, `data/MCM/` | Optional MCM page (light plugin with the MCM Helper quest, and its `config.json`). |
| `tools/` | The xEdit script that built the esp. |
| `docs/` | Nexus page text. |

## Build

Requirements: Visual Studio with MSVC (C++23), [xmake](https://xmake.io), and
[CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG) v19.0.0 extracted next to this folder as
`../Skyrim-lib/commonlibsse-ng-v19.0.0` (the path `xmake.lua` includes).

```
xmake
```

The DLL is written to `build/windows/x64/releasedbg/InventoryRenamer.dll`. The first build downloads
CommonLibSSE-NG's dependencies and takes a while.

## Release package

The Nexus zip has a FOMOD installer: `00 Core` (the DLL and ini, always installed) and `01 MCM` (the esp
and `MCM/Config`, optional), plus `LICENSE`, `EXCEPTIONS.md` and `THIRD-PARTY-NOTICES.md`.

## Licence

Inventory Renamer is free software: you can redistribute it and/or modify it under the terms of the
GNU General Public License as published by the Free Software Foundation, either version 3 of the
License, or (at your option) any later version, with the additional permissions in `EXCEPTIONS.md`
(the same Modding Exception and Linking Exception CommonLibSSE-NG uses, so the plugin may be linked with
Skyrim, SKSE and Windows). See `LICENSE`.

It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

The DLL statically links CommonLibSSE-NG (GPL-3.0-or-later with those exceptions) and other libraries
listed in `THIRD-PARTY-NOTICES.md`.

Developed with the help of an AI assistant (Claude), which wrote much of the code.
