#include "PCH.h"
#include "MenuDump.h"

namespace MenuDump
{
	namespace
	{
		constexpr int         kMaxDepth = 6;       // levels below _root
		constexpr std::size_t kMaxChildren = 40;   // members listed per object
		constexpr std::size_t kMaxLines = 2500;    // whole dump
		constexpr std::size_t kMaxText = 60;       // characters of string values

		std::size_t g_lines = 0;

		const char* TypeName(const RE::GFxValue& a_v)
		{
			using T = RE::GFxValue::ValueType;
			switch (static_cast<T>(static_cast<std::uint32_t>(a_v.GetType()) & static_cast<std::uint32_t>(T::kValueMask))) {
			case T::kUndefined:     return "undefined";
			case T::kNull:          return "null";
			case T::kBoolean:       return "bool";
			case T::kNumber:        return "number";
			case T::kString:
			case T::kStringW:       return "string";
			case T::kObject:        return "object";
			case T::kArray:         return "array";
			case T::kDisplayObject: return "display";
			default:                return "?";
			}
		}

		std::string Short(std::string s)
		{
			std::replace(s.begin(), s.end(), '\n', ' ');
			std::replace(s.begin(), s.end(), '\r', ' ');
			if (s.size() > kMaxText) {
				s.resize(kMaxText);
				s += "...";
			}
			return s;
		}

		std::string Value(const RE::GFxValue& a_v)
		{
			if (a_v.IsString()) return "\"" + Short(a_v.GetString() ? a_v.GetString() : "") + "\"";
			if (a_v.IsNumber()) return std::format("{}", a_v.GetNumber());
			if (a_v.IsBool())   return a_v.GetBool() ? "true" : "false";
			return {};
		}

		void Line(std::string_view a_text)
		{
			if (g_lines == kMaxLines) {
				logger::info("[dump] ... line limit reached, rest skipped");
			}
			if (g_lines++ < kMaxLines) {
				logger::info("[dump] {}", a_text);
			}
		}

		// For display objects: name, position/size, visibility and (for text fields) the text.
		std::string DisplayDetails(const RE::GFxValue& a_v)
		{
			std::string out;
			RE::GFxValue m;
			for (const char* p : { "_x", "_y", "_width", "_height" }) {
				if (a_v.GetMember(p, &m) && m.IsNumber()) {
					out += std::format(" {}={:.0f}", p + 1, m.GetNumber());
				}
			}
			if (a_v.GetMember("_visible", &m) && m.IsBool() && !m.GetBool()) {
				out += " hidden";
			}
			if (a_v.GetMember("text", &m) && m.IsString() && m.GetString() && *m.GetString()) {
				out += " text=\"" + Short(m.GetString()) + "\"";
			}
			return out;
		}

		bool Skip(std::string_view a_name)
		{
			return a_name == "_parent" || a_name == "_root" || a_name == "_global" || a_name == "_level0" || a_name == "this";
		}

		int g_maxDepth = kMaxDepth;

		void Walk(const RE::GFxValue& a_v, const std::string& a_path, int a_depth)
		{
			if (g_lines >= kMaxLines) return;
			const int kMaxDepth = g_maxDepth;  // per-root limit set by Run()

			if (a_v.IsArray()) {
				const auto n = a_v.GetArraySize();
				Line(std::format("{}{} : array[{}]", std::string(a_depth * 2, ' '), a_path, n));
				// a few elements only: item lists hold hundreds of entries
				for (std::uint32_t i = 0; i < n && i < 3 && a_depth < kMaxDepth; ++i) {
					RE::GFxValue e;
					if (a_v.GetElement(i, &e)) {
						Walk(e, std::format("{}[{}]", a_path, i), a_depth + 1);
					}
				}
				return;
			}

			std::string head = std::format("{}{} : {}", std::string(a_depth * 2, ' '), a_path, TypeName(a_v));
			if (a_v.IsDisplayObject()) {
				head += DisplayDetails(a_v);
			} else if (auto val = Value(a_v); !val.empty()) {
				head += " = " + val;
			}
			Line(head);

			const auto type = static_cast<std::uint32_t>(a_v.GetType()) & static_cast<std::uint32_t>(RE::GFxValue::ValueType::kValueMask);
			const bool container = type == static_cast<std::uint32_t>(RE::GFxValue::ValueType::kObject) ||
			                       type == static_cast<std::uint32_t>(RE::GFxValue::ValueType::kDisplayObject);
			if (!container || a_depth >= kMaxDepth) return;

			std::vector<std::pair<std::string, RE::GFxValue>> members;
			std::size_t                                       total = 0;
			a_v.VisitMembers([&](const char* a_name, const RE::GFxValue& a_member) {
				++total;
				if (a_name && !Skip(a_name) && members.size() < kMaxChildren) {
					members.emplace_back(a_name, a_member);
				}
			});
			for (auto& [name, member] : members) {
				Walk(member, name, a_depth + 1);
			}
			if (total > members.size()) {
				Line(std::format("{}  ({} members, {} shown)", std::string(a_depth * 2, ' '), total, members.size()));
			}
		}

		// Paths the hint and the text box may need. Prototype methods don't show up in a member walk,
		// so these are checked by name.
		constexpr const char* kProbes[] = {
			"_global.skyui",
			"_global.skse",
			"_root.Menu_mc",
			"_root.Menu_mc.navPanel",
			"_root.Menu_mc.navPanel.addButton",
			"_root.Menu_mc.navPanel.clearButtons",
			"_root.Menu_mc.navPanel.updateButtons",
			"_root.Menu_mc.bottomBar",
			"_root.Menu_mc.bottomBar.buttonPanel",
			"_root.Menu_mc.bottomBar.buttonPanel.addButton",
			"_root.Menu_mc.BottomBar_mc",
			"_root.Menu_mc.BottomBar_mc.ButtonArray",
			"_root.Menu_mc.BottomBar_mc.SetButtonsArt",
			"_root.Menu_mc.BottomBar_mc.SetButtonText",
			"_root.Menu_mc.inventoryLists",
			"_root.Menu_mc.InventoryLists_mc",
			"_root.Menu_mc.itemCard",
			"_root.Menu_mc.ItemCard_mc",
			"_root.Menu_mc.ItemCardFadeHolder_mc",
			// SkyUI: the bottom bar is rebuilt here on every highlight change
			"_root.Menu_mc.updateBottomBar",
			// vanilla bottom bar and menu: likely method names (no source available)
			"_root.Menu_mc.BottomBar_mc.SetButtonsText",
			"_root.Menu_mc.BottomBar_mc.SetButtonArt",
			"_root.Menu_mc.BottomBar_mc.ShowButton",
			"_root.Menu_mc.BottomBar_mc.HideButtons",
			"_root.Menu_mc.BottomBar_mc.SetPlatform",
			"_root.Menu_mc.BottomBar_mc.UpdatePerItemInfo",
			"_root.Menu_mc.BottomBar_mc.UpdatePlayerInfo",
			"_root.Menu_mc.BottomBar_mc.Buttons",
			"_root.Menu_mc.BottomBar_mc.ButtonRect",
			"_root.Menu_mc.BottomBar_mc.ButtonRect.Button0",
			"_root.Menu_mc.BottomBar_mc.ButtonRect.Button5",
			"_root.Menu_mc.UpdateItemCardInfo",
			"_root.Menu_mc.onItemHighlightChange",
			"_root.Menu_mc.UpdateBottomBar",
			"_root.Menu_mc.SetPlatform",
			"_root.createTextField",
			"_root.createEmptyMovieClip",
			"_root.getNextHighestDepth",
			"_root.Menu_mc.createTextField",
			"_root.Menu_mc.getNextHighestDepth",
			"Stage.width",
			"Stage.height",
		};

		void Run()
		{
			auto* ui = RE::UI::GetSingleton();
			auto  menu = ui ? ui->GetMenu<RE::InventoryMenu>() : nullptr;
			if (!menu || !menu->uiMovie) {
				logger::info("[dump] InventoryMenu not open, nothing dumped");
				return;
			}
			auto& movie = menu->uiMovie;
			g_lines = 0;
			logger::info("[dump] ===== InventoryMenu structure (Debug = true) =====");

			for (const char* p : kProbes) {
				RE::GFxValue v;
				const bool   found = movie->GetVariable(&v, p);
				std::string  extra;
				if (found) {
					extra = v.IsDisplayObject() ? DisplayDetails(v) : Value(v);
				}
				Line(std::format("probe {} -> {}{}{}", p, found ? TypeName(v) : "missing", extra.empty() ? "" : " ", extra));
			}

			// Targeted walks: the item lists and item card are huge, so only Menu_mc's direct children
			// are listed, and only the bottom bars are walked deeply.
			constexpr std::pair<const char*, int> kRoots[] = {
				{ "_root.Menu_mc", 1 },
				{ "_root.Menu_mc.bottomBar", 5 },     // SkyUI
				{ "_root.Menu_mc.BottomBar_mc", 5 },  // vanilla
			};
			for (const auto& [path, depth] : kRoots) {
				RE::GFxValue v;
				if (!movie->GetVariable(&v, path) || v.IsUndefined()) {
					Line(std::format("walk {} -> missing", path));
					continue;
				}
				Line(std::format("walk {} (depth {})", path, depth));
				g_maxDepth = depth;
				Walk(v, path, 0);
			}
			logger::info("[dump] ===== end ({} lines) =====", g_lines);
		}
	}

	void Queue()
	{
		SKSE::GetTaskInterface()->AddUITask([]() { Run(); });
	}
}
