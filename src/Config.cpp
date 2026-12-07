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

		void ParseHotkey(const std::string& a_value)
		{
			Settings s = g_settings;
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
						s.keyName.clear();
						gotKey = true;
					} catch (...) {
						logger::warn("Config: unrecognised key '{}', keeping default", tok);
					}
				}
			}
			if (gotKey) {
				g_settings.key = s.key;
				g_settings.keyName = s.keyName;
				g_settings.shift = s.shift;
				g_settings.ctrl = s.ctrl;
				g_settings.alt = s.alt;
			}
		}

		bool ParseBool(const std::string& v, bool a_default)
		{
			const auto u = Upper(v);
			if (u == "1" || u == "TRUE" || u == "YES") return true;
			if (u == "0" || u == "FALSE" || u == "NO") return false;
			return a_default;
		}
	}

	void Load()
	{
		const std::filesystem::path path{ "Data/SKSE/Plugins/InventoryRenamer.ini" };
		std::ifstream               in(path);
		if (!in) {
			logger::info("Config: {} not found, using defaults (F2)", path.string());
			return;
		}

		for (std::string line; std::getline(in, line);) {
			line = Trim(line);
			if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
			const auto eq = line.find('=');
			if (eq == std::string::npos) continue;
			const auto k = Upper(Trim(line.substr(0, eq)));
			const auto v = Trim(line.substr(eq + 1));

			if (k == "KEY") {
				ParseHotkey(v);
			} else if (k == "ALLOWWEAPONS") {
				g_settings.allowWeapons = ParseBool(v, g_settings.allowWeapons);
			} else if (k == "ALLOWARMOR") {
				g_settings.allowArmor = ParseBool(v, g_settings.allowArmor);
			} else if (k == "INPUTSTYLE") {
				const auto u = Upper(v);
				if (u == "WINDOW") {
					g_settings.gameInput = false;
				} else if (u == "GAME") {
					g_settings.gameInput = true;
				} else {
					logger::warn("Config: InputStyle '{}' not recognised (Game or Window), keeping {}", v, g_settings.gameInput ? "Game" : "Window");
				}
			} else if (k == "SHOWHINT") {
				g_settings.showHint = ParseBool(v, g_settings.showHint);
			} else if (k == "DEBUG") {
				g_settings.debug = ParseBool(v, g_settings.debug);
			} else if (k == "MAXLENGTH") {
				try {
					g_settings.maxLength = std::clamp<std::size_t>(std::stoul(v), 1, 200);
				} catch (...) {}
			}
		}
		logger::info("Config: key=0x{:X} shift={} ctrl={} alt={} input={} showHint={} debug={}", g_settings.key, g_settings.shift, g_settings.ctrl, g_settings.alt, g_settings.gameInput ? "Game" : "Window", g_settings.showHint, g_settings.debug);
	}

	const Settings& Get()
	{
		return g_settings;
	}
}
