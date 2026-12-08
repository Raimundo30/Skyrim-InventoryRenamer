#pragma once

namespace Config
{
	struct Settings
	{
		std::uint32_t key{ 0x3C };  // DirectInput scancode, default F2
		std::string   keyName{ "F2" };  // upper-case name (F2, K...), "" if the key has no name here. Vanilla hint art.
		bool          shift{ false };
		bool          ctrl{ false };
		bool          alt{ false };
		bool          allowWeapons{ true };
		bool          allowArmor{ true };  // includes rings, amulets, circlets
		std::size_t   maxLength{ 64 };
		bool          gameInput{ true };  // InputStyle = Game (box inside the menu) or Window (Win32 box)
		bool          showHint{ true };  // "[key] Rename" button in the inventory's bottom bar
		bool          debug{ false };  // step-by-step log lines (+ menu dump); Debug = true in the ini
		std::uint32_t gamepadButton{ 272 };  // SKSE key code (266-281), default left stick click; 0 = no controller button
	};

	void            Load();
	void            OnDataLoaded();  // load order known: re-read, now deciding whether the MCM's saved values apply
	const Settings& Get();
	std::vector<std::string> TakeWarnings();  // bindings Load() refused (one line each); cleared when taken

	// Controller buttons, as SKSE / SkyUI number them (266 D-pad up ... 279 Y, 280 LT, 281 RT).
	// The game's button events carry an XInput mask instead (0x0010 Start, 0x1000 A...; triggers 0x9 / 0xA).
	std::uint32_t GamepadCode(std::uint32_t a_xinputId);  // 0 if not a known button
	std::uint32_t GamepadMask(std::uint32_t a_code);      // the reverse; 0 if not a button
	const char*   GamepadArtSuffix(std::uint32_t a_code);  // "Start", "L3", "A"... for 360_/PS3_ art; nullptr if none
}
