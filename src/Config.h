#pragma once

namespace Config
{
	struct Settings
	{
		std::uint32_t key{ 0x3C };  // DirectInput scancode, default F2
		bool          shift{ false };
		bool          ctrl{ false };
		bool          alt{ false };
		bool          allowWeapons{ true };
		bool          allowArmor{ true };  // includes rings, amulets, circlets
		std::size_t   maxLength{ 64 };
		bool          debug{ true };  // step-by-step log lines; on while testing
	};

	void            Load();
	const Settings& Get();
}
