#include "PCH.h"
#include "Hint.h"
#include "Config.h"
#include "Rename.h"

namespace Hint
{
	namespace
	{
		constexpr const char* kOriginal = "_irOrigUpdateBottomBar";  // where SkyUI's own function is kept

		// DirectInput scancodes SkyUI uses to draw the modifier keys' art.
		constexpr std::uint32_t kShift = 42;
		constexpr std::uint32_t kCtrl = 29;
		constexpr std::uint32_t kAlt = 56;

		RE::GFxValue KeyControl(RE::GFxMovie* a_movie, std::uint32_t a_keyCode)
		{
			RE::GFxValue c;
			a_movie->CreateObject(&c);
			c.SetMember("keyCode", RE::GFxValue(static_cast<double>(a_keyCode)));
			return c;
		}

		// {keyCode: N} for a single key; an array of them for a combo (SkyUI draws each key's art).
		RE::GFxValue Controls(RE::GFxMovie* a_movie)
		{
			const auto& cfg = Config::Get();
			if (!cfg.shift && !cfg.ctrl && !cfg.alt) {
				return KeyControl(a_movie, cfg.key);
			}
			RE::GFxValue arr;
			a_movie->CreateArray(&arr);
			if (cfg.ctrl) arr.PushBack(KeyControl(a_movie, kCtrl));
			if (cfg.shift) arr.PushBack(KeyControl(a_movie, kShift));
			if (cfg.alt) arr.PushBack(KeyControl(a_movie, kAlt));
			arr.PushBack(KeyControl(a_movie, cfg.key));
			return arr;
		}

		// Adds the Rename button to SkyUI's navPanel if the highlighted item can be renamed.
		void AddButton(RE::GFxMovie* a_movie, RE::GFxValue& a_menu)
		{
			if (!Config::Get().showHint || !Renamer::CanRename()) {
				return;
			}
			RE::GFxValue navPanel;
			if (!a_menu.GetMember("navPanel", &navPanel) || navPanel.IsUndefined() || navPanel.IsNull()) {
				return;
			}
			RE::GFxValue button;
			a_movie->CreateObject(&button);
			RE::GFxValue text;
			a_movie->CreateString(&text, "Rename");
			button.SetMember("text", text);
			button.SetMember("controls", Controls(a_movie));

			navPanel.Invoke("addButton", nullptr, &button, 1);
			const RE::GFxValue relayout(true);
			navPanel.Invoke("updateButtons", nullptr, &relayout, 1);
		}

		// Stands in for SkyUI's updateBottomBar(a_bSelected): runs the original, then adds our button.
		class UpdateBottomBar : public RE::GFxFunctionHandler
		{
		public:
			void Call(Params& a_params) override
			{
				if (!a_params.thisPtr) {
					return;
				}
				a_params.thisPtr->Invoke(kOriginal, a_params.retVal, a_params.args, a_params.argCount);

				const bool selected = a_params.argCount > 0 && a_params.args[0].IsBool() && a_params.args[0].GetBool();
				if (selected) {
					AddButton(a_params.movie, *a_params.thisPtr);
				}
			}
		};

		UpdateBottomBar* Handler()
		{
			static auto* handler = new UpdateBottomBar();  // kept for the whole session (one reference held here)
			return handler;
		}

		void InstallNow()
		{
			auto* ui = RE::UI::GetSingleton();
			auto  menu = ui ? ui->GetMenu<RE::InventoryMenu>() : nullptr;
			if (!menu || !menu->uiMovie) {
				return;
			}
			auto*        movie = menu->uiMovie.get();
			RE::GFxValue mc;
			if (!movie->GetVariable(&mc, "_root.Menu_mc") || mc.IsUndefined()) {
				logger::debug("Hint: _root.Menu_mc not found");
				return;
			}

			RE::GFxValue existing;
			if (mc.GetMember(kOriginal, &existing) && !existing.IsUndefined()) {
				return;  // already installed in this menu
			}
			RE::GFxValue original;
			if (!mc.GetMember("updateBottomBar", &original) || original.IsUndefined()) {
				logger::info("Hint: no SkyUI bottom bar (vanilla inventory), hint not shown yet");
				return;
			}

			RE::GFxValue wrapper;
			movie->CreateFunction(&wrapper, Handler());
			mc.SetMember(kOriginal, original);
			mc.SetMember("updateBottomBar", wrapper);
			logger::info("Hint: SkyUI bottom bar hooked");

			// SkyUI may already have drawn the bar for the highlighted item before this ran: redraw it once.
			RE::GFxValue state;
			RE::GFxValue index;
			const bool   showing = movie->GetVariable(&state, "_root.Menu_mc.inventoryLists._currentState") && state.IsNumber() && state.GetNumber() == 1;  // SHOW_PANEL
			const bool   hasItem = movie->GetVariable(&index, "_root.Menu_mc.inventoryLists.itemList.selectedIndex") && index.IsNumber() && index.GetNumber() >= 0;
			if (showing && hasItem) {
				const RE::GFxValue selected(true);
				mc.Invoke("updateBottomBar", nullptr, &selected, 1);
			}
		}
	}

	void Install()
	{
		if (!Config::Get().showHint) {
			return;
		}
		SKSE::GetTaskInterface()->AddUITask([]() { InstallNow(); });
	}
}
