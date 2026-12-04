#pragma once

// Small stand-in text box (a Win32 window with one edit field, owned by the game window).
// CommonLibSSE-NG does not expose the game's own text-entry box, so this is used instead.
namespace TextPrompt
{
	using Callback = std::function<void(std::optional<std::string>)>;  // nullopt = cancelled

	// Call from the game thread (the current foreground window is taken as the game window).
	// The box runs on its own thread; the callback is invoked on that thread, not the game thread.
	void Show(std::string a_initial, Callback a_done);

	// True while the box window exists.
	bool IsOpen();

	// Re-focuses an open box (e.g. when the hotkey is pressed again while it is hidden behind the game).
	void BringToFront();

	// Closes an open box as "cancelled". Safe to call from any thread.
	void Cancel();

	// Real, current state of the modifier keys (asked from Windows at the moment of the call),
	// so it can never get "stuck" after Alt+Tab or after the rename box took the keyboard focus.
	void GetModifierState(bool& a_shift, bool& a_ctrl, bool& a_alt);
}
