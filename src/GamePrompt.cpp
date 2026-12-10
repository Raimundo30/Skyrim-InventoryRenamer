#include "PCH.h"
#include "GamePrompt.h"
#include "Config.h"
#include "TextPrompt.h"

namespace GamePrompt
{
	namespace
	{
		constexpr const char* kBoxName = "IR_RenameBox";
		constexpr const char* kBoxPath = "_root.IR_RenameBox";
		constexpr const char* kFieldPath = "_root.IR_RenameBox.field";
		constexpr const char* kFont = "$EverywhereMediumFont";

		// Box size and its distance from the top of the screen, in units of a 720-high screen (the default
		// SkyUI / vanilla layout, where the stage is 1280 x 720). Scaled to the menu's real visible area.
		constexpr double kRefH = 720.0;
		constexpr double kBoxW = 520.0;
		constexpr double kBoxH = 100.0;
		constexpr double kBoxY = 250.0;

		std::atomic_bool g_open{ false };       // box requested and not finished
		std::atomic_bool g_finishing{ false };  // Accept/Cancel already queued
		bool             g_textInput = false;   // our AllowTextInput(true) is in effect (UI thread only)
		std::mutex       g_lock;
		Callback         g_callback;
		RE::GFxValue     g_prevFocus;  // CLIK focus before the box opened (UI thread only)

		Callback TakeCallback()
		{
			std::scoped_lock l{ g_lock };
			return std::exchange(g_callback, nullptr);
		}

		void SetTextInput(bool a_on)
		{
			if (g_textInput == a_on) {
				return;
			}
			if (auto* controls = RE::ControlMap::GetSingleton()) {
				controls->AllowTextInput(a_on);
				g_textInput = a_on;
			}
		}

		RE::GFxMovieView* InventoryMovie()
		{
			auto* ui = RE::UI::GetSingleton();
			auto  menu = ui ? ui->GetMenu<RE::InventoryMenu>() : nullptr;
			return menu ? menu->uiMovie.get() : nullptr;
		}

		RE::GFxValue Str(RE::GFxMovie* a_movie, const std::string& a_text)
		{
			RE::GFxValue v;
			a_movie->CreateString(&v, a_text.c_str());
			return v;
		}

		RE::GFxValue Format(RE::GFxMovie* a_movie, double a_size, double a_color)
		{
			RE::GFxValue fmt;
			a_movie->CreateObject(&fmt, "TextFormat");
			fmt.SetMember("font", RE::GFxValue(kFont));
			fmt.SetMember("size", RE::GFxValue(a_size));
			fmt.SetMember("color", RE::GFxValue(a_color));
			fmt.SetMember("align", RE::GFxValue("center"));
			return fmt;
		}

		void Call(RE::GFxValue& a_obj, const char* a_method, std::initializer_list<RE::GFxValue> a_args, RE::GFxValue* a_result = nullptr)
		{
			const std::vector<RE::GFxValue> args(a_args);
			a_obj.Invoke(a_method, a_result, args.data(), args.size());
		}

		RE::GFxValue CreateText(RE::GFxMovie* a_movie, RE::GFxValue& a_box, const char* a_name, double a_depth, double a_x, double a_y, double a_w, double a_h)
		{
			RE::GFxValue field;
			Call(a_box, "createTextField", { RE::GFxValue(a_name), RE::GFxValue(a_depth), RE::GFxValue(a_x), RE::GFxValue(a_y), RE::GFxValue(a_w), RE::GFxValue(a_h) }, &field);
			if (field.IsUndefined() || field.IsNull()) {
				a_box.GetMember(a_name, &field);  // older AS2 semantics: createTextField returns nothing
			}
			(void)a_movie;
			return field;
		}

		void Style(RE::GFxMovie* a_movie, RE::GFxValue& a_field, double a_size, double a_color)
		{
			auto fmt = Format(a_movie, a_size, a_color);
			a_field.SetMember("embedFonts", RE::GFxValue(true));
			a_field.SetMember("multiline", RE::GFxValue(false));
			a_field.SetMember("wordWrap", RE::GFxValue(false));
			Call(a_field, "setNewTextFormat", { fmt });
			Call(a_field, "setTextFormat", { fmt });
		}

		// Stage point -> _root's own coordinates (layouts like Dear Diary or "show player" mods move or scale _root).
		std::pair<double, double> ToRoot(RE::GFxMovie* a_movie, RE::GFxValue& a_root, double a_x, double a_y)
		{
			RE::GFxValue pt;
			a_movie->CreateObject(&pt);
			pt.SetMember("x", RE::GFxValue(a_x));
			pt.SetMember("y", RE::GFxValue(a_y));
			Call(a_root, "globalToLocal", { pt });
			RE::GFxValue x, y;
			if (pt.GetMember("x", &x) && x.IsNumber() && pt.GetMember("y", &y) && y.IsNumber()) {
				return { x.GetNumber(), y.GetNumber() };
			}
			return { a_x, a_y };
		}

		// Places the box centred on the part of the menu that is actually on screen, at the same on-screen size
		// whatever the menu's layout. The old fixed x (centre of a 1280-wide stage) put it half off-screen with
		// inventory replacers that use another stage size or origin.
		void Place(RE::GFxMovieView* a_movie, RE::GFxValue& a_root, RE::GFxValue& a_box)
		{
			auto vis = a_movie->GetVisibleFrameRect();
			double left = vis.left, top = vis.top, right = vis.right, bottom = vis.bottom;
			// The visible rect should be in stage pixels; if it is in twips (20 per pixel), convert it.
			if (auto* def = a_movie->GetMovieDef(); def && def->GetWidth() > 0.0f && (right - left) > def->GetWidth() * 10.0) {
				left /= 20.0, top /= 20.0, right /= 20.0, bottom /= 20.0;
			}
			if (right - left <= 1.0 || bottom - top <= 1.0) {  // nothing usable: the default layout
				left = 0.0, top = 0.0, right = 1280.0, bottom = kRefH;
			}
			const double cx = (left + right) / 2.0;
			const auto [lx, ly] = ToRoot(a_movie, a_root, cx, top);
			const auto [lx2, ly2] = ToRoot(a_movie, a_root, cx, bottom);
			double scale = (ly2 - ly) / kRefH;
			if (!(scale > 0.05 && scale < 20.0)) {
				scale = 1.0;
			}
			a_box.SetMember("_xscale", RE::GFxValue(scale * 100.0));
			a_box.SetMember("_yscale", RE::GFxValue(scale * 100.0));
			a_box.SetMember("_x", RE::GFxValue(lx - kBoxW * scale / 2.0));
			a_box.SetMember("_y", RE::GFxValue(ly + kBoxY * scale));
			logger::debug("Rename box (game): visible {:.0f},{:.0f}-{:.0f},{:.0f}, root top-centre {:.0f},{:.0f}, scale {:.3f}",
				left, top, right, bottom, lx, ly, scale);
		}

		// Builds the box on _root and gives it the keyboard. False if anything essential is missing.
		bool Build(const std::string& a_initial)
		{
			auto* movie = InventoryMovie();
			if (!movie) {
				logger::info("Rename box (game): Inventory menu not open");
				return false;
			}
			RE::GFxValue root;
			if (!movie->GetVariable(&root, "_root") || root.IsUndefined()) {
				return false;
			}

			RE::GFxValue depth;
			root.Invoke("getNextHighestDepth", &depth);
			RE::GFxValue box;
			Call(root, "createEmptyMovieClip", { RE::GFxValue(kBoxName), depth }, &box);
			if (box.IsUndefined() || box.IsNull()) {
				movie->GetVariable(&box, kBoxPath);
			}
			if (box.IsUndefined() || box.IsNull()) {
				logger::info("Rename box (game): could not create the box clip");
				return false;
			}
			Place(movie, root, box);

			// Panel: dark, slightly see-through, thin grey frame; a line under the text like the game's fields.
			Call(box, "lineStyle", { RE::GFxValue(2.0), RE::GFxValue(static_cast<double>(0x7F7F7F)), RE::GFxValue(100.0) });
			Call(box, "beginFill", { RE::GFxValue(0.0), RE::GFxValue(85.0) });
			Call(box, "moveTo", { RE::GFxValue(0.0), RE::GFxValue(0.0) });
			Call(box, "lineTo", { RE::GFxValue(kBoxW), RE::GFxValue(0.0) });
			Call(box, "lineTo", { RE::GFxValue(kBoxW), RE::GFxValue(kBoxH) });
			Call(box, "lineTo", { RE::GFxValue(0.0), RE::GFxValue(kBoxH) });
			Call(box, "lineTo", { RE::GFxValue(0.0), RE::GFxValue(0.0) });
			Call(box, "endFill", {});
			Call(box, "lineStyle", { RE::GFxValue(1.0), RE::GFxValue(static_cast<double>(0x5A5A5A)), RE::GFxValue(100.0) });
			Call(box, "moveTo", { RE::GFxValue(30.0), RE::GFxValue(82.0) });
			Call(box, "lineTo", { RE::GFxValue(kBoxW - 30.0), RE::GFxValue(82.0) });

			auto title = CreateText(movie, box, "title", 1.0, 0.0, 10.0, kBoxW, 26.0);
			if (!title.IsUndefined()) {
				Style(movie, title, 16.0, static_cast<double>(0x999999));
				title.SetMember("selectable", RE::GFxValue(false));
				title.SetMember("text", RE::GFxValue("RENAME"));
			}

			auto field = CreateText(movie, box, "field", 2.0, 30.0, 42.0, kBoxW - 60.0, 38.0);
			if (field.IsUndefined() || field.IsNull()) {
				logger::info("Rename box (game): could not create the text field");
				Call(box, "removeMovieClip", {});
				return false;
			}
			Style(movie, field, 24.0, static_cast<double>(0xFFFFFF));
			field.SetMember("type", RE::GFxValue("input"));
			field.SetMember("selectable", RE::GFxValue(true));
			field.SetMember("maxChars", RE::GFxValue(static_cast<double>(Config::Get().maxLength)));

			// Scaleform's default selection colours don't show on this panel, so the pre-selected name looked like
			// plain text (typing then replaced it without warning). Grey bar + white text, shown even without focus.
			// Colours are 0xAARRGGBB.
			const RE::GFxValue selBack(static_cast<double>(0xFF6E6E6E));
			const RE::GFxValue selText(static_cast<double>(0xFFFFFFFF));
			field.SetMember("selectionBkgColor", selBack);
			field.SetMember("selectionTextColor", selText);
			field.SetMember("inactiveSelectionBkgColor", selBack);
			field.SetMember("inactiveSelectionTextColor", selText);
			field.SetMember("alwaysShowSelection", RE::GFxValue(true));
			field.SetMember("text", Str(movie, a_initial));

			// If the game font isn't reachable from this movie, embedded text is invisible: use a device font.
			RE::GFxValue width;
			if (!a_initial.empty() && field.GetMember("textWidth", &width) && width.IsNumber() && width.GetNumber() <= 0.0) {
				logger::info("Rename box (game): game font not available here, using a system font");
				field.SetMember("embedFonts", RE::GFxValue(false));
				if (!title.IsUndefined()) {
					title.SetMember("embedFonts", RE::GFxValue(false));
				}
			}

			// Keyboard focus: CLIK's FocusHandler (used by both UIs) and Flash's Selection, as SkyUI's dialog does.
			RE::GFxValue focus;
			if (movie->GetVariable(&focus, "gfx.managers.FocusHandler.instance") && !focus.IsUndefined()) {
				Call(focus, "getFocus", { RE::GFxValue(0.0) }, &g_prevFocus);
				Call(focus, "setFocus", { field, RE::GFxValue(0.0) });
			}
			RE::GFxValue selection;
			if (movie->GetVariable(&selection, "Selection") && !selection.IsUndefined()) {
				Call(selection, "setFocus", { field });
				Call(selection, "setSelection", { RE::GFxValue(0.0), RE::GFxValue(static_cast<double>(a_initial.size() + 1)) });
			}
			SetTextInput(true);
			logger::debug("Rename box (game): opened");
			return true;
		}

		// Removes the box and gives focus back. UI thread, menu still alive.
		std::string Teardown()
		{
			std::string text;
			if (auto* movie = InventoryMovie()) {
				RE::GFxValue field;
				RE::GFxValue value;
				if (movie->GetVariable(&field, kFieldPath) && !field.IsUndefined() && field.GetMember("text", &value) && value.IsString() && value.GetString()) {
					text = value.GetString();
				}
				RE::GFxValue focus;
				if (!g_prevFocus.IsUndefined() && movie->GetVariable(&focus, "gfx.managers.FocusHandler.instance") && !focus.IsUndefined()) {
					Call(focus, "setFocus", { g_prevFocus, RE::GFxValue(0.0) });
				}
				RE::GFxValue box;
				if (movie->GetVariable(&box, kBoxPath) && !box.IsUndefined()) {
					Call(box, "removeMovieClip", {});
				}
			}
			g_prevFocus = RE::GFxValue();
			SetTextInput(false);
			return text;
		}

		void Finish(bool a_accepted)
		{
			if (!g_open) {
				return;
			}
			std::string text = Teardown();
			g_open = false;
			g_finishing = false;
			logger::debug("Rename box (game): {}", a_accepted ? "Enter pressed" : "cancelled");
			if (auto cb = TakeCallback()) {
				cb(a_accepted ? std::optional<std::string>{ std::move(text) } : std::nullopt);
			}
		}

		// ---- input filter while the box is open

		bool EditingKey(RE::GFxKey::Code a_code)
		{
			using K = RE::GFxKey::Code;
			return a_code == K::kBackspace || a_code == K::kDelete || a_code == K::kLeft || a_code == K::kRight ||
			       a_code == K::kHome || a_code == K::kEnd;
		}

		double SelectionCall(RE::GFxValue& a_selection, const char* a_method)
		{
			RE::GFxValue r;
			a_selection.Invoke(a_method, &r);
			return r.IsNumber() ? r.GetNumber() : -1.0;
		}

		// Left at the start / Right at the end isn't used by the text field, so CLIK takes it as "move focus to the
		// next control" and the box stops receiving keys. Eat it there; with text selected, collapse the selection
		// to that edge instead, as a normal text box does. True = the key was dealt with here.
		bool HandleEdgeArrow(RE::GFxKey::Code a_code)
		{
			const bool left = a_code == RE::GFxKey::Code::kLeft;
			if (!left && a_code != RE::GFxKey::Code::kRight) {
				return false;
			}
			auto*        movie = InventoryMovie();
			RE::GFxValue selection;
			RE::GFxValue field;
			if (!movie || !movie->GetVariable(&selection, "Selection") || selection.IsUndefined() ||
				!movie->GetVariable(&field, kFieldPath) || field.IsUndefined()) {
				return false;
			}
			RE::GFxValue len;
			const double length = field.GetMember("length", &len) && len.IsNumber() ? len.GetNumber() : 0.0;
			const double caret = SelectionCall(selection, "getCaretIndex");
			const double begin = SelectionCall(selection, "getBeginIndex");
			const double end = SelectionCall(selection, "getEndIndex");

			if (begin >= 0.0 && end > begin) {  // something selected: collapse it to the edge the arrow points at
				const double at = left ? begin : end;
				Call(selection, "setSelection", { RE::GFxValue(at), RE::GFxValue(at) });
				return true;
			}
			return left ? caret <= 0.0 : caret >= length;
		}

		std::optional<RE::UI_MESSAGE_RESULTS> Filter(RE::UIMessage& a_msg)
		{
			using T = RE::UI_MESSAGE_TYPE;
			using E = RE::GFxEvent::EventType;
			switch (a_msg.type.get()) {
			case T::kUserEvent:
				// Menu actions (equip, drop, favorite, close...). Enter / Esc are read from the raw keyboard.
				return RE::UI_MESSAGE_RESULTS::kHandled;
			case T::kScaleformEvent:
				{
					auto* data = static_cast<RE::BSUIScaleformData*>(a_msg.data);
					auto* ev = data ? data->scaleformEvent : nullptr;
					if (!ev) {
						return std::nullopt;
					}
					switch (ev->type.get()) {
					case E::kCharEvent:
						return std::nullopt;  // the typed characters: to the text field
					case E::kKeyDown:
					case E::kKeyUp:
						{
							const auto code = static_cast<RE::GFxKeyEvent*>(ev)->keyCode;
							if (ev->type.get() == E::kKeyDown && HandleEdgeArrow(code)) {
								return RE::UI_MESSAGE_RESULTS::kHandled;
							}
							if (EditingKey(code)) {
								return std::nullopt;
							}
						}
						return RE::UI_MESSAGE_RESULTS::kHandled;  // Tab, search, letters as menu keys...
					case E::kMouseMove:
					case E::kMouseDown:
					case E::kMouseUp:
					case E::kMouseWheel:
						// Hover would move the list highlight, a click would steal the focus.
						return RE::UI_MESSAGE_RESULTS::kHandled;
					default:
						return std::nullopt;
					}
				}
			default:
				return std::nullopt;
			}
		}

		struct ProcessMessageHook
		{
			static RE::UI_MESSAGE_RESULTS thunk(RE::InventoryMenu* a_this, RE::UIMessage& a_msg)
			{
				if (g_open) {
					if (const auto r = Filter(a_msg)) {
						return *r;
					}
				}
				return func(a_this, a_msg);
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};
	}

	void InstallHook()
	{
		REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_InventoryMenu[0] };
		ProcessMessageHook::func = vtbl.write_vfunc(0x4, ProcessMessageHook::thunk);
		logger::info("Rename box (game): InventoryMenu input hook installed");
	}

	void Show(std::string a_initial, Callback a_done)
	{
		{
			std::scoped_lock l{ g_lock };
			g_callback = std::move(a_done);
		}
		g_finishing = false;
		g_open = true;
		SKSE::GetTaskInterface()->AddUITask([initial = std::move(a_initial)]() {
			if (Build(initial)) {
				return;
			}
			// Couldn't draw the box in this menu: use the Win32 box instead, with the same callback.
			g_open = false;
			if (auto cb = TakeCallback()) {
				logger::info("Rename box (game): falling back to the window box");
				TextPrompt::Show(initial, std::move(cb));
			}
		});
	}

	bool IsOpen()
	{
		return g_open;
	}

	void Accept()
	{
		if (g_open && !g_finishing.exchange(true)) {
			SKSE::GetTaskInterface()->AddUITask([]() { Finish(true); });
		}
	}

	void Cancel()
	{
		if (g_open && !g_finishing.exchange(true)) {
			SKSE::GetTaskInterface()->AddUITask([]() { Finish(false); });
		}
	}

	void Abandon()
	{
		if (!g_open.exchange(false)) {
			return;
		}
		g_finishing = false;
		g_prevFocus = RE::GFxValue();
		SKSE::GetTaskInterface()->AddUITask([]() { SetTextInput(false); });
		logger::debug("Rename box (game): Inventory closed while open, cancelled");
		if (auto cb = TakeCallback()) {
			cb(std::nullopt);
		}
	}
}
