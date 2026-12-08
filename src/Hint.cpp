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
		// On a controller: the configured button (SKSE codes are what SkyUI's own gamepad buttons use).
		RE::GFxValue Controls(RE::GFxMovie* a_movie, bool a_gamepad)
		{
			const auto& cfg = Config::Get();
			if (a_gamepad) {
				return KeyControl(a_movie, cfg.gamepadButton);
			}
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
			RE::GFxValue platform;
			const bool   gamepad = a_menu.GetMember("_platform", &platform) && platform.IsNumber() && platform.GetNumber() != 0;
			if (gamepad && Config::Get().gamepadButton == 0) {
				return;  // no controller button set
			}
			RE::GFxValue button;
			a_movie->CreateObject(&button);
			RE::GFxValue text;
			a_movie->CreateString(&text, "Rename");
			button.SetMember("text", text);
			button.SetMember("controls", Controls(a_movie, gamepad));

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

		constexpr const char* kGlyphField = "IR_PadGlyph";  // text field drawing the button in the game's pad font

		double ArtWidth(const RE::GFxValue& a_button)
		{
			RE::GFxValue glyph;
			if (a_button.GetMember(kGlyphField, &glyph) && !glyph.IsUndefined() && Visible(glyph)) {
				return Number(a_button, "_irGlyphW");
			}
			RE::GFxValue art;
			return a_button.GetMember("ButtonArt", &art) && !art.IsUndefined() ? Number(art, "_width") : 0.0;
		}

		// The game's "ControllerButtons" font (fontconfig.txt maps it to fonts_en.swf) has every pad button, D-pad included; the vanilla
		// inventory's art library only has some (no D-pad, Start, Back, LS, LB...). Where the art is missing the
		// button gets placeholder art, hidden, and this glyph is drawn over it. Bounds in em, from the font.
		struct Glyph
		{
			char   ch;
			double xMin, xMax;
		};
		struct PadGlyphs
		{
			Glyph xbox, ps;
		};
		constexpr double kGlyphTop = 0.837;     // em above the baseline (every glyph)
		constexpr double kGlyphHeight = 1.042;  // em
		constexpr double kGlyphScale = 24.0 / 27.0;  // the pad font renders ~12% larger than its metrics: at 1.0 its ring measured 27 px in-game vs 24 for the game's art
		// Colours of the game's own art (360_X / 360_A in inventorymenu.swf): shape 38 is a black disc and a
		// #A6A8AB ring, both alpha 153, placed with alpha x0.6016; the letter shape is #BBBDBF, opaque.
		constexpr double      kRingColor = 0xA6A8AB;
		constexpr double      kDiscColor = 0x000000;
		constexpr double      kRingAlpha = 153.0 / 255.0 * 0.6015625 * 100.0;  // percent, ring and disc
		constexpr double      kSymbolColor = 0xBBBDBF;
		constexpr const char* kGlyphDiscClip = "IR_PadGlyphDisc";  // the dark disc under the ring
		constexpr double      kRingInset = 0.17;  // em from the glyph's outer edge to inside the ring
		constexpr const char* kGlyphTopClip = "IR_PadGlyphTop";    // the glyph again, in the symbol colour...
		constexpr const char* kGlyphMaskClip = "IR_PadGlyphMask";  // ...masked to the inside of the ring
		constexpr PadGlyphs kPadGlyphs[] = {     // SKSE codes 266-281
			{ { 'W', 0.025, 1.067 }, { 'w', 0.029, 1.071 } },  // D-pad up
			{ { 'V', 0.025, 1.067 }, { 'v', 0.029, 1.071 } },  // D-pad down
			{ { 'T', 0.025, 1.067 }, { 't', 0.029, 1.071 } },  // D-pad left
			{ { 'U', 0.025, 1.067 }, { 'u', 0.029, 1.071 } },  // D-pad right
			{ { 'O', 0.029, 1.071 }, { 'p', 0.005, 2.878 } },  // Start / Options
			{ { 'E', 0.029, 1.071 }, { 'e', 0.016, 2.293 } },  // Back / Share
			{ { 'H', 0.029, 1.071 }, { 'f', 0.027, 1.392 } },  // LS click / L3
			{ { 'M', 0.029, 1.071 }, { 'l', 0.027, 1.392 } },  // RS click / R3
			{ { 'G', 0.018, 1.382 }, { 'g', 0.042, 1.406 } },  // LB / L1
			{ { 'L', 0.027, 1.392 }, { 'm', 0.052, 1.416 } },  // RB / R1
			{ { 'A', 0.026, 1.069 }, { 'a', 0.024, 1.065 } },  // A / cross
			{ { 'B', 0.029, 1.069 }, { 'd', 0.024, 1.066 } },  // B / circle
			{ { 'C', 0.029, 1.070 }, { 'c', 0.024, 1.065 } },  // X / square
			{ { 'D', 0.029, 1.071 }, { 'b', 0.024, 1.066 } },  // Y / triangle
			{ { 'I', 0.022, 1.387 }, { 'j', 0.027, 1.392 } },  // LT / L2
			{ { 'N', 0.027, 1.392 }, { 'o', 0.052, 1.416 } },  // RT / R2
		};

		// PlayStation art when the platform is one of CrossPlatformButtons' PS ones; Xbox art otherwise.
		bool PsPlatform(RE::GFxMovie* a_movie, double a_platform)
		{
			for (const char* name : { "PLATFORM_PS3", "PLATFORM_PROSPERO" }) {
				RE::GFxValue v;
				const auto   path = std::string("_global.Components.CrossPlatformButtons.") + name;
				if (a_movie->GetVariable(&v, path.c_str()) && v.IsNumber() && v.GetNumber() == a_platform) {
					return true;
				}
			}
			return false;
		}

		void HideGlyph(RE::GFxValue& a_button)
		{
			for (const char* name : { kGlyphField, kGlyphTopClip, kGlyphMaskClip, kGlyphDiscClip }) {
				RE::GFxValue part;
				if (a_button.GetMember(name, &part) && !part.IsUndefined()) {
					part.SetMember("_visible", RE::GFxValue(false));
				}
			}
		}

		// A text field for one pad glyph, made once.
		RE::GFxValue GlyphField(RE::GFxMovie* a_movie, RE::GFxValue& a_parent, const char* a_name)
		{
			RE::GFxValue field;
			if (a_parent.GetMember(a_name, &field) && !field.IsUndefined()) {
				return field;
			}
			RE::GFxValue depth, name;
			a_parent.Invoke("getNextHighestDepth", &depth);
			a_movie->CreateString(&name, a_name);
			const RE::GFxValue args[6] = { name, depth, RE::GFxValue(0.0), RE::GFxValue(0.0), RE::GFxValue(10.0), RE::GFxValue(10.0) };
			a_parent.Invoke("createTextField", nullptr, args, 6);
			if (!a_parent.GetMember(a_name, &field) || field.IsUndefined()) {
				return {};
			}
			field.SetMember("embedFonts", RE::GFxValue(true));
			field.SetMember("selectable", RE::GFxValue(false));
			RE::GFxValue autoSize;
			a_movie->CreateString(&autoSize, "left");
			field.SetMember("autoSize", autoSize);
			return field;
		}

		// a_depth < 0: below everything the button has (used for the disc under the ring).
		RE::GFxValue Clip(RE::GFxMovie* a_movie, RE::GFxValue& a_parent, const char* a_name, double a_depth = 0.0)
		{
			RE::GFxValue clip;
			if (a_parent.GetMember(a_name, &clip) && !clip.IsUndefined()) {
				return clip;
			}
			RE::GFxValue depth(a_depth), name;
			if (a_depth >= 0.0) {
				a_parent.Invoke("getNextHighestDepth", &depth);
			}
			a_movie->CreateString(&name, a_name);
			const RE::GFxValue args[2] = { name, depth };
			a_parent.Invoke("createEmptyMovieClip", nullptr, args, 2);
			a_parent.GetMember(a_name, &clip);
			return clip;
		}

		// Sets the glyph in the outlined pad font; returns the line's ascent (baseline = 2 px gutter + ascent).
		double SetGlyph(RE::GFxMovie* a_movie, RE::GFxValue& a_field, char a_ch, double a_size, double a_color)
		{
			RE::GFxValue format, font;
			a_movie->CreateObject(&format, "TextFormat");
			a_movie->CreateString(&font, "ControllerButtonsInverted");  // outlined, like the game's art
			format.SetMember("font", font);
			format.SetMember("size", RE::GFxValue(a_size));
			format.SetMember("color", RE::GFxValue(a_color));
			a_field.Invoke("setNewTextFormat", nullptr, &format, 1);
			const char   text[2] = { a_ch, '\0' };
			RE::GFxValue textV;
			a_movie->CreateString(&textV, text);
			a_field.SetMember("text", textV);
			a_field.Invoke("setTextFormat", nullptr, &format, 1);

			double             ascent = a_size * 0.9;
			RE::GFxValue       metrics;
			const RE::GFxValue line(0.0);
			if (a_field.Invoke("getLineMetrics", &metrics, &line, 1) && metrics.IsObject()) {
				ascent = Number(metrics, "ascent", ascent);
			}
			return ascent;
		}

		void Call(RE::GFxValue& a_obj, const char* a_fn, std::initializer_list<double> a_args)
		{
			std::vector<RE::GFxValue> args;
			for (double v : a_args) {
				args.emplace_back(v);
			}
			a_obj.Invoke(a_fn, nullptr, args.data(), static_cast<std::uint32_t>(args.size()));
		}

		// Filled rounded rectangle (a circle when square); each corner is two 45-degree quadratic curves.
		void DrawRoundRect(RE::GFxValue& a_clip, double a_x, double a_y, double a_w, double a_h, double a_color = 0xFFFFFF, double a_alpha = 100.0)
		{
			const double r = (std::min)(a_w, a_h) / 2.0;
			const double k = r * 0.41421356;  // tan(22.5): control point offset
			const double d = r * 0.29289322;  // 1 - cos(45): mid point offset
			const double l = a_x, t = a_y, rt = a_x + a_w, b = a_y + a_h;
			a_clip.Invoke("clear");
			Call(a_clip, "beginFill", { a_color, a_alpha });
			Call(a_clip, "moveTo", { l + r, t });
			Call(a_clip, "lineTo", { rt - r, t });
			Call(a_clip, "curveTo", { rt - r + k, t, rt - d, t + d });
			Call(a_clip, "curveTo", { rt, t + r - k, rt, t + r });
			Call(a_clip, "lineTo", { rt, b - r });
			Call(a_clip, "curveTo", { rt, b - r + k, rt - d, b - d });
			Call(a_clip, "curveTo", { rt - r + k, b, rt - r, b });
			Call(a_clip, "lineTo", { l + r, b });
			Call(a_clip, "curveTo", { l + r - k, b, l + d, b - d });
			Call(a_clip, "curveTo", { l, b - r + k, l, b - r });
			Call(a_clip, "lineTo", { l, t + r });
			Call(a_clip, "curveTo", { l, t + r - k, l + d, t + d });
			Call(a_clip, "curveTo", { l + r - k, t, l + r, t });
			a_clip.Invoke("endFill");
		}

		// Placeholder art for every platform (keeps the label where the game would put it), shown on this platform.
		void UsePlaceholderArt(RE::GFxMovie* a_movie, RE::GFxValue& a_button, double a_platform)
		{
			RE::GFxValue art, keyArt, xboxArt, psArt;
			a_movie->CreateObject(&art);
			a_movie->CreateString(&keyArt, Config::Get().keyName.c_str());
			a_movie->CreateString(&xboxArt, "360_A");
			a_movie->CreateString(&psArt, "PS3_A");
			art.SetMember("PCArt", keyArt);
			art.SetMember("XBoxArt", xboxArt);
			art.SetMember("PS3Art", psArt);
			a_button.Invoke("SetArt", nullptr, &art, 1);
			const RE::GFxValue args[2] = { RE::GFxValue(a_platform), RE::GFxValue(false) };
			a_button.Invoke("SetPlatform", nullptr, args, 2);
			a_button.SetMember("_irPlaceholder", RE::GFxValue(true));
		}

		// On a controller: if the button's art is missing (or a placeholder), draw the glyph over the art's bounds,
		// right-aligned to its right edge (wide glyphs such as LB grow to the left, away from the label).
		void UpdateGlyph(RE::GFxMovie* a_movie, RE::GFxValue& a_button, bool a_keyboard)
		{
			const auto code = Config::Get().gamepadButton;
			if (a_keyboard || code < 266 || code > 281) {
				HideGlyph(a_button);
				return;
			}
			RE::GFxValue platformV;
			const double platform = a_movie->GetVariable(&platformV, "_root.Menu_mc.iPlatform") && platformV.IsNumber() ? platformV.GetNumber() : 0.0;

			RE::GFxValue art;
			const bool   hasArt = a_button.GetMember("ButtonArt", &art) && !art.IsUndefined() && art.IsDisplayObject();
			RE::GFxValue placeholder;
			const bool   isPlaceholder = a_button.GetMember("_irPlaceholder", &placeholder) && placeholder.IsBool() && placeholder.GetBool();
			if (hasArt && !isPlaceholder) {
				HideGlyph(a_button);  // the game has art for this button
				return;
			}
			if (!hasArt) {
				UsePlaceholderArt(a_movie, a_button, platform);
				if (!a_button.GetMember("ButtonArt", &art) || art.IsUndefined()) {
					logger::debug("Hint (vanilla): no art for the button and no placeholder art either");
					return;
				}
			}
			art.SetMember("_visible", RE::GFxValue(false));

			const auto&  pads = kPadGlyphs[code - 266];
			const Glyph& g = PsPlatform(a_movie, platform) ? pads.ps : pads.xbox;
			const double artX = Number(art, "_x"), artY = Number(art, "_y");
			const double artW = Number(art, "_width"), artH = Number(art, "_height");
			const double boxH = artH > 0.0 ? artH : 26.0;
			const double size = boxH * kGlyphScale / kGlyphHeight;
			const double inset = boxH * (1.0 - kGlyphScale) / 2.0;  // centres the glyph in the art box

			// Bottom: the whole glyph in the ring colour. Top: the same glyph in the symbol colour, masked to the
			// inside of the ring, so the ring stays dim and the symbol bright, as in the game's art.
			RE::GFxValue field = GlyphField(a_movie, a_button, kGlyphField);
			RE::GFxValue top = Clip(a_movie, a_button, kGlyphTopClip);
			RE::GFxValue mask = Clip(a_movie, a_button, kGlyphMaskClip);
			RE::GFxValue disc = Clip(a_movie, a_button, kGlyphDiscClip, -16000.0);
			RE::GFxValue topField = top.IsUndefined() ? RE::GFxValue() : GlyphField(a_movie, top, "t");
			if (field.IsUndefined()) {
				logger::debug("Hint (vanilla): could not create the glyph field");
				return;
			}
			const double ascent = SetGlyph(a_movie, field, g.ch, size, kRingColor);
			const double glyphW = (g.xMax - g.xMin) * size;
			const double fx = artX + artW - inset - glyphW - 2.0 - g.xMin * size;
			const double fy = artY + inset - 2.0 - ascent + kGlyphTop * size;
			field.SetMember("_x", RE::GFxValue(fx));
			field.SetMember("_y", RE::GFxValue(fy));
			field.SetMember("_alpha", RE::GFxValue(kRingAlpha));
			field.SetMember("_visible", RE::GFxValue(true));

			const double inkL = fx + 2.0 + g.xMin * size;
			const double inkT = artY + inset;
			if (!disc.IsUndefined()) {
				DrawRoundRect(disc, inkL, inkT, glyphW, kGlyphHeight * size, kDiscColor, kRingAlpha);
				disc.SetMember("_visible", RE::GFxValue(true));
			}

			if (!topField.IsUndefined() && !mask.IsUndefined()) {
				SetGlyph(a_movie, topField, g.ch, size, kSymbolColor);
				topField.SetMember("_x", RE::GFxValue(fx));
				topField.SetMember("_y", RE::GFxValue(fy));
				const double ri = kRingInset * size;
				DrawRoundRect(mask, inkL + ri, inkT + ri, glyphW - 2.0 * ri, kGlyphHeight * size - 2.0 * ri);
				top.Invoke("setMask", nullptr, &mask, 1);
				top.SetMember("_visible", RE::GFxValue(true));
				mask.SetMember("_visible", RE::GFxValue(true));
			}
			a_button.SetMember("_irGlyphW", RE::GFxValue((std::max)(glyphW + 2.0 * inset, artW)));
			logger::debug("Hint (vanilla): glyph '{}' for button {} (art x={:.1f} y={:.1f} w={:.1f} h={:.1f}, size {:.1f}, ascent {:.1f})",
				g.ch, code, artX, artY, artW, artH, size, ascent);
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

		// "Rename (Shift)" on the keyboard when modifiers are needed; plain "Rename" on a controller.
		void SetLabel(RE::GFxMovie* a_movie, RE::GFxValue& a_button, bool a_keyboard)
		{
			const auto& cfg = Config::Get();
			std::string label = "Rename";
			if (a_keyboard && (cfg.ctrl || cfg.shift || cfg.alt)) {
				label += std::format(" ({}{}{})", cfg.ctrl ? "Ctrl+" : "", cfg.shift ? "Shift+" : "", cfg.alt ? "Alt+" : "");
				label.erase(label.size() - 2, 1);  // drop the last '+'
			}
			RE::GFxValue current;
			if (a_button.GetMember("label", &current) && current.IsString() && current.GetString() && label == current.GetString()) {
				return;
			}
			RE::GFxValue text;
			a_movie->CreateString(&text, label.c_str());
			a_button.SetMember("label", text);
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
			const bool   hasArt = keyboard || Config::Get().gamepadButton != 0;  // 0: no controller button
			const double state = ListState(a_movie);
			const bool   canRename = Renamer::CanRename();
			const bool   show = Config::Get().showHint && hasArt && ItemListShowing(state) && canRename;
			button.SetMember("_visible", RE::GFxValue(show));
			if (!show) {
				LogDecision(std::format("hidden (list state {}, keyboard {}, has art {}, renamable {})", state, keyboard, hasArt, canRename));
				return;
			}
			SetLabel(a_movie, button, keyboard);
			UpdateGlyph(a_movie, button, keyboard);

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
			SetLabel(a_movie, button, true);

			// Art for every platform; the button picks one in SetPlatform (PS5 art is derived from the PS3 name).
			const char*       pad = Config::GamepadArtSuffix(cfg.gamepadButton);
			// A name the game lacks (D-pad, or LS in the vanilla inventory) leaves no art: UpdateGlyph draws it instead.
			const std::string xbox = std::string("360_") + (pad ? pad : "None");
			const std::string ps = std::string("PS3_") + (pad ? pad : "None");
			RE::GFxValue      art;
			a_movie->CreateObject(&art);
			RE::GFxValue keyArt, xboxArt, psArt;
			a_movie->CreateString(&keyArt, cfg.keyName.c_str());
			a_movie->CreateString(&xboxArt, xbox.c_str());
			a_movie->CreateString(&psArt, ps.c_str());
			art.SetMember("PCArt", keyArt);
			art.SetMember("XBoxArt", xboxArt);
			art.SetMember("PS3Art", psArt);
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
