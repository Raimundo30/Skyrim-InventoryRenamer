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
			logger::info("InventoryMenu found, itemList=0x{:X}", reinterpret_cast<std::uintptr_t>(list));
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
						logger::info("Selection via selectedEntry.itemIndex={} (items={})", i, a_list->items.size());
						return a_list->items[static_cast<std::uint32_t>(i)];
					}
				}
			}
			logger::info("Selection via vanilla selectedIndex fallback (items={})", a_list->items.size());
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
			if (!xList && (entry->IsWorn() || entry->IsQuestObject())) {
				a_error = "This item can't be renamed right now";
				return std::nullopt;
			}

			logger::info("Highlighted {:08X} '{}' hasExtraList={}", obj->GetFormID(), obj->GetName() ? obj->GetName() : "", xList != nullptr);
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

	bool Apply(RE::FormID a_formID, std::string a_name, std::string& a_error)
	{
		a_name = Sanitize(std::move(a_name), Config::Get().maxLength);
		if (a_name.empty()) {
			a_error = "Empty name, nothing changed";
			return false;
		}

		const auto r = Resolve(a_error);
		if (!r) {
			return false;
		}
		if (r->obj->GetFormID() != a_formID) {
			a_error = "Highlighted item changed, nothing renamed";
			return false;
		}

		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			a_error = "No player";
			return false;
		}

		if (r->xList) {
			// Case A: stack already has extra data -> set/replace its custom name in place.
			if (auto* t = r->xList->GetByType<RE::ExtraTextDisplayData>()) {
				t->SetName(a_name.c_str());
			} else {
				RE::ExtraTextDisplayData* t2 = nullptr;
				if (auto* health = r->xList->GetByType<RE::ExtraHealth>()) {
					t2 = new RE::ExtraTextDisplayData(r->obj, health->health);  // keeps the tempering suffix working
				} else {
					t2 = new RE::ExtraTextDisplayData(a_name.c_str());
				}
				t2->SetName(a_name.c_str());
				r->xList->Add(t2);
			}
		} else {
			// Case B: plain stack. Pull one copy out and put it back with its own extra data attached.
			auto* xl = new RE::ExtraDataList();
			auto* t = new RE::ExtraTextDisplayData(a_name.c_str());
			t->SetName(a_name.c_str());
			xl->Add(t);
			player->RemoveItem(r->obj, 1, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
			player->AddObjectToContainer(r->obj, xl, 1, nullptr);
		}

		logger::info("Name stored ({}), refreshing list", r->xList ? "existing extra data" : "new extra data");
		RefreshInventory();
		logger::info("Renamed {:08X} to '{}'", a_formID, a_name);
		return true;
	}
}
