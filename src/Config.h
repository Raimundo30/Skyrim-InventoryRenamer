#pragma once

namespace Config
{
	struct Settings
	{
		std::uint32_t key{ 0x3C };  // DirectInput scancode, default F2
		std::string   keyName{ "F2" };  // as written in the ini (upper case); "" if given as a number. Vanilla hint art.
		bool          shift{ false };
		bool          ctrl{ false };
		bool          alt{ false };
		bool          allowWeapons{ true };
		bool          allowArmor{ true };  // includes rings, amulets, circlets
		std::size_t   maxLength{ 64 };
		bool          gameInput{ true };  // InputStyle = Game (box inside the menu) or Window (Win32 box)
		bool          showHint{ true };  // "[key] Rename" button in the inventory's bottom bar
		bool          debug{ false };  // step-by-step log lines (+ menu dump); Debug = true in the ini
	};

	void            Load();
	const Settings& Get();
}
