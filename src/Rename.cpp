#include "PCH.h"
#include "Rename.h"
#include "Config.h"

namespace Renamer
{
	namespace
	{
		struct Resolved
		{
			RE::ItemList*           list{ nullptr };
			RE::InventoryEntryData* entry{ nullptr };
			RE::TESBoundObject*     obj{ nullptr };
			RE::ExtraDataList*      xList{ nullptr };  // nullptr = plain stack with no extra data yet
		};

		RE::ItemList* GetInventoryList()
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui || !ui->IsMenuOpen(RE::InventoryMenu::MENU_NAME)) {
				return nullptr;
			}
			auto menu = ui->GetMenu<RE::InventoryMenu>();
			if (!menu.get()) {
				logger::warn("InventoryMenu is open but its pointer is null");
				return nullptr;
			}
			auto* list = menu->GetRuntimeData().itemList;
			logger::debug("InventoryMenu found, itemList=0x{:X}", reinterpret_cast<std::uintptr_t>(list));
			return list;
		}

		// SkyUI filters and sorts the list, so the highlighted row's position is not the engine index.
		// Each entry carries "itemIndex" (the engine index); prefer that, and fall back to the vanilla path.
		RE::ItemList::Item* GetSelectedItem(RE::ItemList* a_list)
		{
			RE::GFxValue entry;
			if (a_list->root.GetMember("selectedEntry", &entry) && entry.IsObject()) {
				RE::GFxValue idx;
				if (entry.GetMember("itemIndex", &idx) && idx.IsNumber()) {
					const auto i = static_cast<std::int32_t>(idx.GetNumber());
					if (i >= 0 && static_cast<std::size_t>(i) < a_list->items.size()) {
						logger::debug("Selection via selectedEntry.itemIndex={} (items={})", i, a_list->items.size());
						return a_list->items[static_cast<std::uint32_t>(i)];
					}
				}
			}
			logger::debug("Selection via vanilla selectedIndex fallback (items={})", a_list->items.size());
			return a_list->GetSelectedItem();
		}

		std::optional<Resolved> Resolve(std::string& a_error)
		{
			auto* list = GetInventoryList();
			if (!list) {
				a_error = "Inventory is not open";
				return std::nullopt;
			}
			auto* item = GetSelectedItem(list);
			if (!item || !item->data.objDesc) {
				a_error = "No item highlighted";
				return std::nullopt;
			}

			auto* entry = item->data.objDesc;
			auto* obj = entry->object;  // not GetObject(): Windows.h #defines that name
			if (!obj) {
				a_error = "No item highlighted";
				return std::nullopt;
			}

			const auto& cfg = Config::Get();
			const bool  allowed = (obj->IsWeapon() && cfg.allowWeapons) || (obj->IsArmor() && cfg.allowArmor);
			if (!allowed) {
				a_error = "This item type can't be renamed";
				return std::nullopt;
			}

			// Each inventory row is one stack: either one extra-data list (tempered, enchanted, favorited,
			// equipped...) or none at all (plain item).
			RE::ExtraDataList* xList = nullptr;
			if (entry->extraLists) {
				for (auto* x : *entry->extraLists) {
					if (x) {
						xList = x;
						break;
					}
				}
			}
			if (entry->IsQuestObject()) {
				a_error = "Quest items can't be renamed";
				return std::nullopt;
			}
			// Items whose name a quest supplies (via a message on the name data) aren't flagged as quest objects,
			// and the game ignores renames on them: refuse here, before the box opens.
			if (xList) {
				if (const auto* t = xList->GetByType<RE::ExtraTextDisplayData>(); t && (t->displayNameText || t->ownerQuest)) {
					a_error = "Quest items can't be renamed";
					return std::nullopt;
				}
			}
			if (!xList && entry->IsWorn()) {
				a_error = "This item can't be renamed right now";
				return std::nullopt;
			}

			logger::debug("Highlighted {:08X} '{}' hasExtraList={}", obj->GetFormID(), obj->GetName() ? obj->GetName() : "", xList != nullptr);
			return Resolved{ list, entry, obj, xList };
		}

		std::string CurrentName(const Resolved& r)
		{
			if (r.xList) {
				if (auto* t = r.xList->GetByType<RE::ExtraTextDisplayData>()) {
					if (t->ownerInstance.get() == RE::ExtraTextDisplayData::DisplayDataType::kCustomName && t->displayName.c_str()) {
						std::string s{ t->displayName.c_str() };
						// customNameLength excludes the "(Legendary)"-style tempering suffix
						if (t->customNameLength > 0 && t->customNameLength <= s.size()) {
							s.resize(t->customNameLength);
						}
						return s;
					}
				}
			}
			const char* base = r.obj->GetName();
			return base ? base : "";
		}

		// CommonLibSSE-NG cross-runtime builds (SE+AE both enabled) declare BaseExtraList with no members, so
		// sizeof(RE::ExtraDataList) is smaller than the game's real object and `new RE::ExtraDataList()` lets the
		// game's constructor write past the end of the allocation (heap corruption -> crash a moment later).
		// Allocate the real size on the game heap and run the game's own constructor on it.
		RE::ExtraDataList* NewExtraDataList()
		{
			constexpr std::size_t kGameSize = 0x20;  // AE 1.6.629+: vtable, data, presence, lock (SE needs 0x18)
			logger::debug("NewExtraDataList: C++ sizeof={:#x}, allocating {:#x}", sizeof(RE::ExtraDataList), kGameSize);
			void* mem = RE::malloc(kGameSize);
			if (!mem) {
				return nullptr;
			}
			std::memset(mem, 0, kGameSize);
			auto* xl = static_cast<RE::ExtraDataList*>(mem);
			REL::Relocation<void(RE::ExtraDataList*)> ctor{ RELOCATION_ID(11437, 11583) };  // same as ExtraDataList()
			ctor(xl);
			return xl;
		}

		// The menu's row (item->data.objDesc) is the menu's own copy of the inventory entry: it shares the
		// ExtraDataList objects with the player's real entry, but not the list that holds them. So a new extra
		// list has to go on the player's real entry in InventoryChanges, or the next refresh throws it away.
		RE::InventoryEntryData* FindRealEntry(RE::TESBoundObject* a_obj)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* changes = player ? player->GetInventoryChanges() : nullptr;
			if (!changes || !changes->entryList) {
				return nullptr;
			}
			for (auto* e : *changes->entryList) {
				if (e && e->object == a_obj) {
					return e;
				}
			}
			return nullptr;
		}

		// Asks the menu itself to rebuild the list so the new name shows immediately.
		void RefreshInventory()
		{
			if (auto* ui = RE::UI::GetSingleton()) {
				auto menu = ui->GetMenu<RE::InventoryMenu>();
				if (menu.get()) {
					menu->RefreshItemList();
				}
			}
		}

		std::string Sanitize(std::string s, std::size_t a_max)
		{
			s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char c) { return c < 0x20 || c == 0x7F; }), s.end());
			const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
			s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
			s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
			if (s.size() > a_max) s.resize(a_max);
			return s;
		}
	}

	std::optional<Target> GetTarget(std::string& a_error)
	{
		const auto r = Resolve(a_error);
		if (!r) {
			return std::nullopt;
		}
		return Target{ r->obj->GetFormID(), CurrentName(*r) };
	}

	bool Apply(RE::FormID a_formID, std::string a_name, std::string& a_error, std::string& a_note)
	{
		a_name = Sanitize(std::move(a_name), Config::Get().maxLength);

		const auto r = Resolve(a_error);
		if (!r) {
			return false;
		}
		if (r->obj->GetFormID() != a_formID) {
			a_error = "Highlighted item changed, nothing renamed";
			return false;
		}

		if (a_name.empty()) {
			// Blank name = restore the default: drop the player-set name and let the game rebuild it.
			auto* text = r->xList ? r->xList->GetByType<RE::ExtraTextDisplayData>() : nullptr;
			if (!text || !text->IsPlayerSet()) {
				a_error = "This item has no custom name to clear";
				return false;
			}
			logger::debug("Apply: blank name, removing custom name data");
			r->xList->RemoveByType(RE::ExtraDataType::kTextDisplayData);  // unlinks and deletes it
			RefreshInventory();
			logger::info("Restored default name of {:08X}", a_formID);
			return true;
		}

		if (r->xList) {
			// Case A: the row already has extra data (equipped, tempered, enchanted, favorited...): name it in place.
			// Every item in this row shares that data, so a row of several identical items is renamed together.
			const auto count = r->xList->GetCount();
			auto*      text = r->xList->GetByType<RE::ExtraTextDisplayData>();
			if (text) {
				logger::debug("Apply: updating existing name data");
				text->SetName(a_name.c_str());
			} else {
				logger::debug("Apply: adding name data to existing extra data");
				text = new RE::ExtraTextDisplayData(a_name.c_str());  // the constructor stores the name
				r->xList->Add(text);
			}
			// The game ignores SetName on names that a quest controls; report that instead of claiming success.
			if (!text->IsPlayerSet()) {
				a_error = "This item's name is set by a quest and can't be changed";
				return false;
			}
			if (count > 1) {
				a_note = std::format("Renamed all {} items in this stack", count);
				logger::info("{} (they share one entry)", a_note);
			}
		} else {
			// Case B: plain row with no extra data. Split one copy off in place by giving the entry a new
			// extra-data list (no ExtraCount = 1 item) carrying the name; the other copies keep the original name.
			// Don't remove/re-add the item: with a single copy that frees the entry the open menu still points at.
			auto* real = FindRealEntry(r->obj);
			if (!real) {
				logger::debug("Apply: no entry for {:08X} in the player's InventoryChanges", a_formID);
				a_error = "This item can't be renamed";
				return false;
			}
			std::int32_t inLists = 0;
			if (real->extraLists) {
				for (auto* x : *real->extraLists) {
					if (x) inLists += x->GetCount();
				}
			}
			logger::debug("Apply: real entry countDelta={} inExtraLists={}", real->countDelta, inLists);
			if (real->countDelta - inLists < 1) {
				a_error = "This item can't be renamed right now";
				return false;
			}
			auto* xl = NewExtraDataList();  // not `new RE::ExtraDataList()`: see NewExtraDataList
			if (!xl) {
				a_error = "Out of memory, nothing renamed";
				return false;
			}
			xl->Add(new RE::ExtraTextDisplayData(a_name.c_str()));
			logger::debug("Apply: plain row, splitting one copy into its own named extra data");
			real->AddExtraList(xl);
		}

		logger::debug("Name stored, refreshing list");
		RefreshInventory();
		logger::info("Renamed {:08X} to '{}'", a_formID, a_name);
		return true;
	}
}
