#include "PCH.h"
#include "Config.h"

namespace Config
{
	namespace
	{
		Settings g_settings;

		std::string Trim(std::string s)
		{
			const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
			s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
			s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
			return s;
		}

		std::string Upper(std::string s)
		{
			std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
			return s;
		}

		// DirectInput scancodes for the common keys. Anything else: use the number (e.g. 0x3C or 60).
		const std::unordered_map<std::string, std::uint32_t>& KeyTable()
		{
			static const std::unordered_map<std::string, std::uint32_t> t{
				{ "F1", 0x3B }, { "F2", 0x3C }, { "F3", 0x3D }, { "F4", 0x3E }, { "F5", 0x3F }, { "F6", 0x40 },
				{ "F7", 0x41 }, { "F8", 0x42 }, { "F9", 0x43 }, { "F10", 0x44 }, { "F11", 0x57 }, { "F12", 0x58 },
				{ "Q", 0x10 }, { "W", 0x11 }, { "E", 0x12 }, { "R", 0x13 }, { "T", 0x14 }, { "Y", 0x15 },
				{ "U", 0x16 }, { "I", 0x17 }, { "O", 0x18 }, { "P", 0x19 }, { "A", 0x1E }, { "S", 0x1F },
				{ "D", 0x20 }, { "F", 0x21 }, { "G", 0x22 }, { "H", 0x23 }, { "J", 0x24 }, { "K", 0x25 },
				{ "L", 0x26 }, { "Z", 0x2C }, { "X", 0x2D }, { "C", 0x2E }, { "V", 0x2F }, { "B", 0x30 },
				{ "N", 0x31 }, { "M", 0x32 },
				{ "1", 0x02 }, { "2", 0x03 }, { "3", 0x04 }, { "4", 0x05 }, { "5", 0x06 },
				{ "6", 0x07 }, { "7", 0x08 }, { "8", 0x09 }, { "9", 0x0A }, { "0", 0x0B },
				{ "INSERT", 0xD2 }, { "DELETE", 0xD3 }, { "HOME", 0xC7 }, { "END", 0xCF },
				{ "PAGEUP", 0xC9 }, { "PAGEDOWN", 0xD1 }
			};
			return t;
		}

		struct Pad
		{
			const char*   name;  // as written in the ini
			std::uint32_t xinput;
			std::uint32_t code;  // SKSE
			const char*   art;  // suffix of the vanilla art names (360_xxx / PS3_xxx)
		};
		constexpr Pad kPads[] = {
			{ "DPADUP", 0x0001, 266, nullptr },
			{ "DPADDOWN", 0x0002, 267, nullptr },
			{ "DPADLEFT", 0x0004, 268, nullptr },
			{ "DPADRIGHT", 0x0008, 269, nullptr },
			{ "START", 0x0010, 270, "Start" },
			{ "BACK", 0x0020, 271, "Back" },
			{ "LS", 0x0040, 272, "L3" },  // stick clicks
			{ "RS", 0x0080, 273, "R3" },
			{ "LB", 0x0100, 274, "LB" },
			{ "RB", 0x0200, 275, "RB" },
			{ "A", 0x1000, 276, "A" },
			{ "B", 0x2000, 277, "B" },
			{ "X", 0x4000, 278, "X" },
			{ "Y", 0x8000, 279, "Y" },
			{ "LT", 0x0009, 280, "LT" },
			{ "RT", 0x000A, 281, "RT" },
		};

		std::vector<std::string>                     g_warnings;  // rejected MCM bindings, shown in game after the Journal closes
		std::unordered_map<std::string, long> g_lastRaw;   // last value seen per MCM key: warn once per new value

		bool IsNew(const std::string& a_key, long a_value)
		{
			const auto it = g_lastRaw.find(a_key);
			const bool changed = it == g_lastRaw.end() || it->second != a_value;
			g_lastRaw[a_key] = a_value;
			return changed;
		}

		std::string PadName(std::uint32_t a_code)
		{
			for (const auto& p : kPads) {
				if (p.code == a_code) return p.name;
			}
			return "none";
		}

		void ParseGamepad(Settings& s, const std::string& a_value)
		{
			const auto u = Upper(Trim(a_value));
			if (u.empty() || u == "NONE" || u == "OFF" || u == "0") {
				s.gamepadButton = 0;
				return;
			}
			std::uint32_t code = 0;
			for (const auto& p : kPads) {
				if (u == p.name || (u == "L3" && p.code == 272) || (u == "R3" && p.code == 273)) {
					code = p.code;
				}
			}
			if (!code) {
				try {
					const auto n = static_cast<std::uint32_t>(std::stoul(u, nullptr, 0));
					if (n >= 266 && n <= 281) code = n;
				} catch (...) {}
			}
			if (code == 276 || code == 277) {  // A / B accept and cancel the rename box (as in the MCM)
				logger::warn("Config: GamepadButton '{}' can't be used (it accepts / cancels the rename box), keeping {}", a_value, PadName(s.gamepadButton));
				return;
			}
			if (code) {
				s.gamepadButton = code;
				return;
			}
			logger::warn("Config: GamepadButton '{}' not recognised, keeping {}", a_value, PadName(s.gamepadButton));
		}

		std::string NameForKey(std::uint32_t a_key)
		{
			for (const auto& [name, code] : KeyTable()) {
				if (code == a_key) return name;
			}
			return {};
		}

		void ParseHotkey(Settings& a_out, const std::string& a_value)
		{
			Settings s = a_out;
			s.shift = s.ctrl = s.alt = false;

			std::vector<std::string> tokens;
			std::stringstream        ss(a_value);
			for (std::string tok; std::getline(ss, tok, '+');) {
				tokens.push_back(Upper(Trim(tok)));
			}
			if (tokens.empty()) {
				return;
			}

			bool gotKey = false;
			for (std::size_t i = 0; i < tokens.size(); ++i) {
				const auto& tok = tokens[i];
				if (tok == "SHIFT") {
					s.shift = true;
				} else if (tok == "CTRL" || tok == "CONTROL") {
					s.ctrl = true;
				} else if (tok == "ALT") {
					s.alt = true;
				} else if (auto it = KeyTable().find(tok); it != KeyTable().end()) {
					s.key = it->second;
					s.keyName = tok;
					gotKey = true;
				} else {
					try {
						s.key = static_cast<std::uint32_t>(std::stoul(tok, nullptr, 0));
						s.keyName = NameForKey(s.key);
						gotKey = true;
					} catch (...) {
						logger::warn("Config: unrecognised key '{}', keeping default", tok);
					}
				}
			}
			if (gotKey) {
				a_out.key = s.key;
				a_out.keyName = s.keyName;
				a_out.shift = s.shift;
				a_out.ctrl = s.ctrl;
				a_out.alt = s.alt;
			}
		}

		bool ParseBool(const std::string& v, bool a_default)
		{
			const auto u = Upper(v);
			if (u == "1" || u == "TRUE" || u == "YES") return true;
			if (u == "0" || u == "FALSE" || u == "NO") return false;
			return a_default;
		}

		std::optional<long> ParseInt(const std::string& v)
		{
			try {
				return std::stol(v, nullptr, 0);
			} catch (...) {
				return std::nullopt;
			}
		}

		// One "key = value" line. Handles both our ini's names and MCM Helper's (iKey, bShift... in [General]).
		void Apply(Settings& s, const std::string& k, const std::string& v)
		{
			if (k == "KEY") {
				ParseHotkey(s, v);
			} else if (k == "IKEY") {
				// The MCM's binding dialog has no cancel: Esc or a controller button pressed to get out of it gets
				// bound. Those keep the previous key (-1, unbound, too).
				if (auto n = ParseInt(v); n && *n > 0) {
					if (*n == 1 || *n >= 256) {
						if (IsNew(k, *n)) g_warnings.push_back(std::format("{} can't be the rename key; keeping {}", *n == 1 ? "Esc" : (*n >= 266 ? "A controller button" : "A mouse button"),
							s.keyName.empty() ? std::format("key {}", s.key) : s.keyName));
					} else {
						s.key = static_cast<std::uint32_t>(*n);
						s.keyName = NameForKey(s.key);
					}
				}
			} else if (k == "GAMEPADBUTTON") {
				ParseGamepad(s, v);
			} else if (k == "IGAMEPADKEY") {
				// A and B accept / cancel the rename box (and equip / leave the menu): not allowed. Keyboard keys
				// (Esc pressed to get out of the dialog) keep the previous button.
				if (auto n = ParseInt(v); n && *n != static_cast<long>(s.gamepadButton)) {
					if (*n < 0) {
						s.gamepadButton = 0;  // cleared in the MCM
					} else if (*n >= 266 && *n <= 281 && *n != 276 && *n != 277) {
						s.gamepadButton = static_cast<std::uint32_t>(*n);
					} else {
						const auto keep = PadName(s.gamepadButton);
						if (IsNew(k, *n)) g_warnings.push_back(std::format("{} can't be the controller rename button; keeping {}",
							*n == 276 ? "A" : *n == 277 ? "B" : "A keyboard key", keep));
					}
				}
			} else if (k == "BSHIFT") {
				s.shift = ParseBool(v, s.shift);
			} else if (k == "BCTRL") {
				s.ctrl = ParseBool(v, s.ctrl);
			} else if (k == "BALT") {
				s.alt = ParseBool(v, s.alt);
			} else if (k == "ALLOWWEAPONS" || k == "BALLOWWEAPONS") {
				s.allowWeapons = ParseBool(v, s.allowWeapons);
			} else if (k == "ALLOWARMOR" || k == "BALLOWARMOR") {
				s.allowArmor = ParseBool(v, s.allowArmor);
			} else if (k == "INPUTSTYLE") {  // not shipped or in the MCM: add InputStyle = Window by hand for the Win32 box
				const auto u = Upper(v);
				if (u == "WINDOW") {
					s.gameInput = false;
				} else if (u == "GAME") {
					s.gameInput = true;
				} else {
					logger::warn("Config: InputStyle '{}' not recognised (Game or Window), keeping {}", v, s.gameInput ? "Game" : "Window");
				}
			} else if (k == "SHOWHINT" || k == "BSHOWHINT") {
				s.showHint = ParseBool(v, s.showHint);
			} else if (k == "DEBUG" || k == "BDEBUG") {
				s.debug = ParseBool(v, s.debug);
			} else if (k == "MAXLENGTH" || k == "IMAXLENGTH") {
				if (auto n = ParseInt(v); n && *n > 0) {
					s.maxLength = std::clamp<std::size_t>(static_cast<std::size_t>(*n), 1, 200);
				}
			}
		}

		bool ReadFile(Settings& s, const std::filesystem::path& a_path)
		{
			std::ifstream in(a_path);
			if (!in) {
				return false;
			}
			for (std::string line; std::getline(in, line);) {
				line = Trim(line);
				if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
				const auto eq = line.find('=');
				if (eq == std::string::npos) continue;
				Apply(s, Upper(Trim(line.substr(0, eq))), Trim(line.substr(eq + 1)));
			}
			return true;
		}
	}

	namespace
	{
		bool g_dataLoaded = false;

		// The MCM page needs SkyUI (MCM Helper runs inside its menu) and our esp. Without them nobody can change
		// the MCM's saved values, so a file left over from an earlier setup must not override the plugin's ini.
		bool McmActive()
		{
			auto* data = g_dataLoaded ? RE::TESDataHandler::GetSingleton() : nullptr;
			return data && data->LookupModByName("SkyUI_SE.esp") && data->LookupModByName("InventoryRenamer.esp");
		}
	}

	void OnDataLoaded()
	{
		g_dataLoaded = true;
		Load();
	}

	void Load()
	{
		const std::filesystem::path iniPath{ "Data/SKSE/Plugins/InventoryRenamer.ini" };
		const std::filesystem::path mcmPath{ "Data/MCM/Settings/InventoryRenamer.ini" };  // written by MCM Helper

		g_warnings.clear();
		Settings s;  // defaults, then the plugin's ini, then the MCM's saved values (only when the MCM can run)
		if (!ReadFile(s, iniPath)) {
			logger::info("Config: {} not found, using defaults (F2)", iniPath.string());
		}
		const bool mcm = McmActive() && ReadFile(s, mcmPath);
		if (!McmActive() && g_dataLoaded && std::filesystem::exists(mcmPath)) {
			logger::info("Config: SkyUI or InventoryRenamer.esp not loaded, MCM settings ignored (the ini rules)");
		}
		g_settings = std::move(s);

		logger::info("Config{}: key=0x{:X} ({}) shift={} ctrl={} alt={} input={} showHint={} maxLength={} weapons={} armor={} debug={} gamepad={}",
			mcm ? " (+MCM)" : "", g_settings.key, g_settings.keyName.empty() ? "no name" : g_settings.keyName, g_settings.shift, g_settings.ctrl,
			g_settings.alt, g_settings.gameInput ? "Game" : "Window", g_settings.showHint, g_settings.maxLength, g_settings.allowWeapons,
			g_settings.allowArmor, g_settings.debug, g_settings.gamepadButton);
	}

	std::vector<std::string> TakeWarnings()
	{
		return std::exchange(g_warnings, {});
	}

	const Settings& Get()
	{
		return g_settings;
	}

	std::uint32_t GamepadCode(std::uint32_t a_xinputId)
	{
		for (const auto& p : kPads) {
			if (p.xinput == a_xinputId) return p.code;
		}
		return 0;
	}

	std::uint32_t GamepadMask(std::uint32_t a_code)
	{
		for (const auto& p : kPads) {
			if (p.code == a_code) return p.xinput;
		}
		return 0;
	}

	const char* GamepadArtSuffix(std::uint32_t a_code)
	{
		for (const auto& p : kPads) {
			if (p.code == a_code) return p.art;
		}
		return nullptr;
	}
}
