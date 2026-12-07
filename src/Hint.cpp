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

		// ---------------------------------------------------------------- vanilla UI
		// The vanilla bar has four fixed CLIK buttons (BottomBar_mc.Buttons). We copy the spare Button3 into a
		// fifth one, and re-place it after anything that can change the bar. Layout follows Bethesda's own
		// PositionButtons: next._x = prev._x + prev label width + spacing + next art width.

		constexpr const char* kVanillaButton = "IR_RenameButton";
		constexpr double      kDefaultSpacing = 20.0;

		// Functions that can change the bar or the highlighted item. Each original is kept under its own name.
		struct Wrap
		{
			const char* owner;
			const char* name;
			const char* original;
		};
		constexpr Wrap kVanillaWraps[] = {
			{ "_root.Menu_mc.BottomBar_mc", "SetButtonText", "_irOrig_SetButtonText" },
			{ "_root.Menu_mc.BottomBar_mc", "SetButtonsText", "_irOrig_SetButtonsText" },
			{ "_root.Menu_mc.BottomBar_mc", "SetButtonArt", "_irOrig_SetButtonArt" },
			{ "_root.Menu_mc.BottomBar_mc", "SetButtonsArt", "_irOrig_SetButtonsArt" },
			{ "_root.Menu_mc.BottomBar_mc", "SetPlatform", "_irOrig_SetPlatform" },
			{ "_root.Menu_mc", "onItemHighlightChange", "_irOrig_onItemHighlightChange" },
			{ "_root.Menu_mc", "UpdateItemCardInfo", "_irOrig_UpdateItemCardInfo" },
			{ "_root.Menu_mc", "onShowItemsList", "_irOrig_onShowItemsList" },
			{ "_root.Menu_mc", "onHideItemsList", "_irOrig_onHideItemsList" },
		};

		double Number(const RE::GFxValue& a_obj, const char* a_member, double a_default = 0.0)
		{
			RE::GFxValue v;
			return a_obj.GetMember(a_member, &v) && v.IsNumber() ? v.GetNumber() : a_default;
		}

		bool Visible(const RE::GFxValue& a_clip)
		{
			RE::GFxValue v;
			return a_clip.GetMember("_visible", &v) && v.IsBool() && v.GetBool();
		}

		double LabelWidth(const RE::GFxValue& a_button)
		{
			RE::GFxValue tf;
			if (!a_button.GetMember("textField", &tf) || tf.IsUndefined()) {
				return 0.0;
			}
			RE::GFxValue       metrics;
			const RE::GFxValue line(0.0);
			if (tf.Invoke("getLineMetrics", &metrics, &line, 1) && metrics.IsObject()) {
				return Number(metrics, "width");
			}
			return Number(tf, "textWidth");
		}

		double ArtWidth(const RE::GFxValue& a_button)
		{
			RE::GFxValue art;
			return a_button.GetMember("ButtonArt", &art) && !art.IsUndefined() ? Number(art, "_width") : 0.0;
		}

		// Vanilla InventoryLists counts panels: 1 = category column only, 2 = categories + items (SkyUI's 1 means
		// "item list shown", which is why the first version never showed the button). -1 = state not readable.
		double ListState(RE::GFxMovie* a_movie)
		{
			for (const char* path : { "_root.Menu_mc.InventoryLists_mc.currentState", "_root.Menu_mc.InventoryLists_mc._currentState" }) {
				RE::GFxValue v;
				if (a_movie->GetVariable(&v, path) && v.IsNumber()) {
					return v.GetNumber();
				}
			}
			return -1.0;
		}

		bool ItemListShowing(double a_state)
		{
			return a_state < 0.0 || a_state == 2.0;  // unknown: let CanRename() decide alone
		}

		double ArtFrame(const RE::GFxValue& a_button)
		{
			RE::GFxValue art;
			return a_button.GetMember("ButtonArt", &art) && !art.IsUndefined() ? Number(art, "_currentframe", -1.0) : -1.0;
		}

		// Debug: one line per change of the hint's decision, so highlight changes don't flood the log.
		void LogDecision(const std::string& a_line)
		{
			static std::string last;
			if (a_line != last) {
				last = a_line;
				logger::debug("Hint (vanilla): {}", a_line);
			}
		}

		// The bar tells its own buttons the platform when the menu opens; our copy is made later, so without this
		// it shows gamepad art. Re-sent whenever the menu's platform differs from the button's.
		void SyncPlatform(RE::GFxMovie* a_movie, RE::GFxValue& a_button)
		{
			RE::GFxValue platform;
			const double menuPlatform = a_movie->GetVariable(&platform, "_root.Menu_mc.iPlatform") && platform.IsNumber() ? platform.GetNumber() : 0.0;
			if (Number(a_button, "CurrentPlatform", -1.0) == menuPlatform) {
				return;
			}
			const RE::GFxValue args[2] = { RE::GFxValue(menuPlatform), RE::GFxValue(false) };
			a_button.Invoke("SetPlatform", nullptr, args, 2);
			logger::debug("Hint (vanilla): button platform set to {}", menuPlatform);
		}

		void RefreshVanilla(RE::GFxMovie* a_movie)
		{
			RE::GFxValue bar;
			RE::GFxValue button;
			if (!a_movie->GetVariable(&bar, "_root.Menu_mc.BottomBar_mc") || bar.IsUndefined() ||
				!bar.GetMember(kVanillaButton, &button) || button.IsUndefined()) {
				return;
			}

			SyncPlatform(a_movie, button);

			RE::GFxValue platform;
			const bool   keyboard =!a_movie->GetVariable(&platform, "_root.Menu_mc.iPlatform") || !platform.IsNumber() || platform.GetNumber() == 0;
			const double state = ListState(a_movie);
			const bool   canRename = Renamer::CanRename();
			const bool   show = Config::Get().showHint && keyboard && ItemListShowing(state) && canRename;
			button.SetMember("_visible", RE::GFxValue(show));
			if (!show) {
				LogDecision(std::format("hidden (list state {}, keyboard {}, renamable {})", state, keyboard, canRename));
				return;
			}

			// The visible native buttons, left to right.
			RE::GFxValue                 buttons;
			std::vector<RE::GFxValue>    shown;
			if (bar.GetMember("Buttons", &buttons) && buttons.IsArray()) {
				for (std::uint32_t i = 0; i < buttons.GetArraySize(); ++i) {
					RE::GFxValue b;
					if (buttons.GetElement(i, &b) && !b.IsUndefined() && Visible(b)) {
						shown.push_back(b);
					}
				}
			}
			std::sort(shown.begin(), shown.end(), [](const RE::GFxValue& a, const RE::GFxValue& b) { return Number(a, "_x") < Number(b, "_x"); });

			// Spacing as the game laid it out, when two buttons show it; else Bethesda's 20.
			double spacing = kDefaultSpacing;
			if (shown.size() >= 2) {
				const double s = Number(shown[1], "_x") - Number(shown[0], "_x") - LabelWidth(shown[0]) - ArtWidth(shown[1]);
				if (s >= 5.0 && s <= 60.0) {
					spacing = s;
				}
			}

			double x = ArtWidth(button);
			double y = Number(button, "_y");
			if (!shown.empty()) {
				const auto& last = shown.back();
				x = Number(last, "_x") + LabelWidth(last) + spacing + ArtWidth(button);
				y = Number(last, "_y");
			}
			button.SetMember("_x", RE::GFxValue(x));
			button.SetMember("_y", RE::GFxValue(y));

			std::string natives;
			for (const auto& b : shown) {
				natives += std::format(" [x={:.0f} art={:.0f} frame={}]", Number(b, "_x"), ArtWidth(b), ArtFrame(b));
			}
			LogDecision(std::format("shown at x={:.0f} y={:.0f} (list state {}, spacing {:.0f}, our art w={:.0f} frame={}, visible now {}, alpha {}); natives:{}",
				x, y, state, spacing, ArtWidth(button), ArtFrame(button), Visible(button), Number(button, "_alpha", -1.0), natives));
		}

		// Stands in for one vanilla function (its original's name is the userData): runs it, then re-places the hint.
		class VanillaWrapper : public RE::GFxFunctionHandler
		{
		public:
			void Call(Params& a_params) override
			{
				if (a_params.thisPtr && a_params.userData) {
					a_params.thisPtr->Invoke(static_cast<const char*>(a_params.userData), a_params.retVal, a_params.args, a_params.argCount);
				}
				RefreshVanilla(a_params.movie);
			}
		};

		VanillaWrapper* VanillaHandler()
		{
			static auto* handler = new VanillaWrapper();  // kept for the whole session
			return handler;
		}

		void InstallVanilla(RE::GFxMovie* a_movie)
		{
			RE::GFxValue bar;
			if (!a_movie->GetVariable(&bar, "_root.Menu_mc.BottomBar_mc") || bar.IsUndefined()) {
				logger::info("Hint: no known bottom bar in this inventory menu, hint not shown");
				return;
			}
			RE::GFxValue existing;
			if (bar.GetMember(kVanillaButton, &existing) && !existing.IsUndefined()) {
				return;  // already installed in this menu
			}
			RE::GFxValue source;
			if (!bar.GetMember("Button3", &source) || source.IsUndefined()) {
				logger::info("Hint: vanilla Button3 not found, hint not shown");
				return;
			}

			// A fifth button, copied from the spare one.
			RE::GFxValue depth;
			bar.Invoke("getNextHighestDepth", &depth);
			const RE::GFxValue dupArgs[2] = { RE::GFxValue(kVanillaButton), depth };
			RE::GFxValue       button;
			source.Invoke("duplicateMovieClip", &button, dupArgs, 2);
			if (button.IsUndefined() || !button.IsDisplayObject()) {
				bar.GetMember(kVanillaButton, &button);
			}
			if (button.IsUndefined()) {
				logger::info("Hint: could not copy vanilla Button3, hint not shown");
				return;
			}

			const auto& cfg = Config::Get();
			std::string label = "Rename";
			if (cfg.ctrl || cfg.shift || cfg.alt) {
				label += std::format(" ({}{}{})", cfg.ctrl ? "Ctrl+" : "", cfg.shift ? "Shift+" : "", cfg.alt ? "Alt+" : "");
				label.erase(label.size() - 2, 1);  // drop the last '+'
			}
			RE::GFxValue text;
			a_movie->CreateString(&text, label.c_str());
			button.SetMember("label", text);

			RE::GFxValue art;
			a_movie->CreateObject(&art);
			RE::GFxValue keyArt;
			a_movie->CreateString(&keyArt, cfg.keyName.c_str());
			art.SetMember("PCArt", keyArt);
			art.SetMember("XBoxArt", RE::GFxValue("360_A"));  // hidden on gamepad anyway
			art.SetMember("PS3Art", RE::GFxValue("PS3_A"));
			button.Invoke("SetArt", nullptr, &art, 1);
			button.SetMember("_visible", RE::GFxValue(false));

			// Re-place the hint after anything that can change the bar.
			int wrapped = 0;
			for (const auto& w : kVanillaWraps) {
				RE::GFxValue owner;
				RE::GFxValue original;
				if (!a_movie->GetVariable(&owner, w.owner) || owner.IsUndefined() ||
					!owner.GetMember(w.name, &original) || original.IsUndefined()) {
					continue;
				}
				RE::GFxValue fn;
				a_movie->CreateFunction(&fn, VanillaHandler(), const_cast<char*>(w.original));
				owner.SetMember(w.original, original);
				owner.SetMember(w.name, fn);
				++wrapped;
			}

			RE::GFxValue frame;
			RE::GFxValue artClip;
			if (button.GetMember("ButtonArt", &artClip) && !artClip.IsUndefined()) {
				artClip.GetMember("_currentframe", &frame);
			}
			RE::GFxValue state;
			const bool   stateKnown = a_movie->GetVariable(&state, "_root.Menu_mc.InventoryLists_mc.currentState") && state.IsNumber();
			logger::info("Hint: vanilla bottom bar hooked ({} functions, key art '{}' frame {}, list state {})", wrapped,
				cfg.keyName, frame.IsNumber() ? frame.GetNumber() : -1.0, stateKnown ? "known" : "unknown");

			RefreshVanilla(a_movie);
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
				InstallVanilla(movie);  // no SkyUI: vanilla inventory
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
