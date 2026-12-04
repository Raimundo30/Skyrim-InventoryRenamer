#pragma once

// Small stand-in text box (a topmost Win32 window with one edit field).
// CommonLibSSE-NG does not expose the game's own text-entry box, so v1 uses this.
// Swap this file out if a native in-game box turns out to be reachable later.
namespace TextPrompt
{
	using Callback = std::function<void(std::optional<std::string>)>;  // nullopt = cancelled

	// Call from the game thread (the current foreground window is taken as the game window).
	// Runs on its own thread; the callback is invoked on that thread, not the game thread.
	void Show(std::string a_initial, Callback a_done);
}
