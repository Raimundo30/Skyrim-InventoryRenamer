#pragma once

// v1.1: the rename box drawn inside the Inventory menu itself (game font, Scaleform text field), instead of
// the Win32 window in TextPrompt. Same pattern as SkyUI's own text-input dialog: an input TextField with
// focus, plus ControlMap::AllowTextInput. While it is open, a hook on InventoryMenu::ProcessMessage keeps
// menu actions (equip, drop, Tab...) from firing; Enter / Esc come from the raw keyboard (see main.cpp).
namespace GamePrompt
{
	using Callback = std::function<void(std::optional<std::string>)>;  // nullopt = cancelled

	// Patches InventoryMenu::ProcessMessage. Call once at plugin load.
	void InstallHook();

	// Opens the box in the open Inventory menu, pre-filled with a_initial. a_done is called once, from the UI
	// thread (or the thread that cancels). If the box can't be built, falls back to the Win32 box.
	void Show(std::string a_initial, Callback a_done);

	bool IsOpen();

	// Enter / Esc from the keyboard. Safe to call from any thread; the work runs as a UI task.
	void Accept();
	void Cancel();

	// The Inventory menu is closing: give up without touching its (dying) movie.
	void Abandon();
}
