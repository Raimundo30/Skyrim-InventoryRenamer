# InventoryRenamer v0.2

SKSE plugin for Skyrim SE/AE (tested on runtime 1.7.104, CommonLibSSE-NG v16.12.0).
Press a key in the Inventory to rename the highlighted weapon, armor piece or jewelry.
The name is stored on that item's own entry (the same name data the enchanting table uses), so it is
saved with your game, has no limit on how many items you rename, and doesn't touch other items of the same type.

## Status
- Works in-game on 1.7.104 without SkyUI: finding the highlighted item, storing the name and refreshing the list
  were all confirmed by the 2026-11-30 test log.
- Not yet tested: SkyUI, save/load persistence, tempered items, the v0.2 changes below.
- One unexplained crash in the 2026-11-30 test; v0.2 logs every step so the next one can be traced.

## Build
Own project folder, e.g. `C:\Dev\InventoryRenamer` (separate from the Disenchanter).
`xmake.lua` expects the shared CommonLibSSE-NG at `C:\Dev\lib\commonlibsse-ng` (`includes("../lib/commonlibsse-ng")`).
Run `xmake`, which builds `build\windows\x64\releasedbg\InventoryRenamer.dll`.

## Install (Vortex)
Zip this layout and use Vortex "Install From File", then Deploy:
```
SKSE/Plugins/InventoryRenamer.dll
SKSE/Plugins/InventoryRenamer.ini
```
For later rebuilds, replace the DLL in the mod's staging folder and redeploy.
Log: `Documents\My Games\Skyrim Special Edition\SKSE\InventoryRenamer.log`.

## Settings (InventoryRenamer.ini)
- `Key`: hotkey, e.g. `F2`, `Y`, `Shift+F2`, `Ctrl+R`, or a DirectInput scancode like `0x3C`.
- `AllowWeapons`, `AllowArmor`: which item types can be renamed.
- `MaxLength`: maximum name length.
- `Debug`: step-by-step log lines. Leave on while testing.

## How it behaves
- Hotkey: opens a small "Rename item" box pre-filled with the current name. Enter saves, Esc cancels.
- Clicking back into the game or Alt+Tab cancels the box instead of leaving it open in the background.
- Hotkey again while a box is open brings that box back to the front.
- Closing the Inventory while the box is open cancels it.
- Refused actions (wrong item type, quest item, nothing highlighted) play the menu "cancel" sound.
  The reason also appears as a notification after you close the menu, and in the log.
- A row of several identical items that share one entry (e.g. two copies favorited together) is renamed as a group;
  you get a notification saying so. A plain row of identical items renames only one copy.

## Test checklist
1. Log shows the version, the runtime and "Ready: input and menu listeners registered".
2. Rename a weapon, then a second, different weapon, several times in a row. Each rename should work.
3. While the box is open, click the game window: the box should cancel, and the log should say "lost focus".
4. Press the hotkey on a potion: you should hear the cancel sound.
5. Rename, save, reload: the name should still be there.
6. A tempered item ("Steel Sword (Fine)"): the box should show the name without the suffix, and the suffix should
   appear exactly once after renaming, also after save/load.
7. A plain item with several copies (e.g. 3 iron daggers): only one copy gets the new name, and the count stays at 3.
8. With SkyUI on: repeat 2 and 5.

## Known limits
- Inventory menu only (no containers or barter yet).
- An empty name means cancel. There is no "restore original name", because that would also wipe names given at the enchanting table.
- The box is a Windows window, not part of the game's UI. In exclusive fullscreen it may stay hidden behind the game;
  use borderless window (the log warns when the box can't take the focus).
- Names use your Windows ANSI code page characters, so the game's font limits apply.

## Changelog
- 0.2.0: the rename box is owned by the game window, cancels when it loses focus, comes back when the hotkey is pressed
  again, and closes with the Inventory. Modifier keys are read live, which fixes the hotkey dying after Alt+Tab.
  Refusals play a sound. Quest items are refused, quest-locked names report an error instead of claiming success,
  and renaming a shared stack is announced. `Debug` INI option added.
- 0.1.x: first working build on 1.7.104.
