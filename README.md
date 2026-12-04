# InventoryRenamer (v0.1, source only, not compiled or tested)

Press a key (default F2) in the Inventory to rename the highlighted weapon / armor / jewelry.
The name is stored on that single item stack (the same custom-name data enchanted items use), so it
survives saves, has no cap, and doesn't rename other items of the same type.

## Build
Own project folder, e.g. `C:\Dev\InventoryRenamer` (do NOT mix it into the Disenchanter project).
`xmake.lua` is based on the Disenchanter's and expects the shared CommonLibSSE-NG at `C:\Dev\lib\commonlibsse-ng`
(`includes("../lib/commonlibsse-ng")`). Then `xmake` builds `InventoryRenamer.dll`.
With `SKYRIM_MODS_PATH` or `SKYRIM_PATH` set, the DLL, PDB and a default INI are copied to `SKSE/Plugins`
(the INI is only copied if none exists yet).
Log: `Documents/My Games/Skyrim Special Edition/SKSE/InventoryRenamer.log`.

## Test checklist (in this order)
1. Log shows "Input sink registered" after the main menu.
2. Open Inventory, highlight a sword, press F2: the small "Rename item" box should appear, pre-filled. (Biggest unknown: runs only if the game is borderless/windowed; exclusive fullscreen may hide it.)
3. Type a name, Enter: the row updates immediately. Reopen Inventory, save, reload: name persists.
4. Repeat with SkyUI ON and OFF (checks the highlighted-row detection under both UIs).
5. Two items of the same type, one renamed: only the highlighted one changes.
6. A tempered item ("Steel Sword (Fine)"): the box pre-fills the base name; after renaming the suffix appears once, also after save/load.
7. An equipped item, a favorited item, an enchanted item you named at the table.
8. A plain item with no extra data (e.g. a fresh Iron Dagger from a vendor): the code removes one copy and re-adds it with the name. Check it doesn't duplicate or lose the item.

## Known v1 limits
- Inventory menu only (Container menu comes next; owner handling needs care).
- Empty name = cancel. "Restore original" is left out because clearing the name would also wipe names given at the enchanting table.
- Names are limited to your Windows ANSI code page characters (the game's font limits apply).
- The hint "[F2] Rename" in the bottom bar is v1.1.

## Not verified (written from CommonLibSSE-NG headers, never run)
- Reading the highlighted row via `selectedEntry.itemIndex` (SkyUI) with `selectedIndex` fallback (vanilla).
- Tempering suffix handling when creating a fresh custom-name entry on an item that has ExtraHealth.
- `ItemList::Update` refreshing the row under SkyUI (if not, reopening the menu shows the new name).
