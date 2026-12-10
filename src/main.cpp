#include "PCH.h"
#include "Config.h"
#include "GamePrompt.h"
#include "Hint.h"
#include "MenuDump.h"
#include "Rename.h"
#include "TextPrompt.h"

namespace
{
	// True from the moment the box is requested until its result has been handled on the game thread.
	std::atomic_bool g_busy{ false };

	// Debug only: dump the menu structure once per Inventory opening, on the first hotkey press.
	std::atomic_bool g_dumpedThisOpening{ false };

	// HUD notifications are hidden while a menu is open, so refusals also get a sound you can hear right away.
	void Refuse(const std::string& a_why)
	{
		logger::info("Refused: {}", a_why);
		RE::PlaySound("UIMenuCancel");
		RE::SendHUDMessage::ShowHUDMessage(a_why.c_str());
	}

	void BeginRename()
	{
		std::string err;
		const auto  target = Renamer::GetTarget(err);
		if (!target) {
			Refuse(err);
			return;
		}

		g_busy = true;
		auto done = [t = *target](std::optional<std::string> a_result) {
			// Back to the game thread before touching any game state.
			SKSE::GetTaskInterface()->AddTask([t, a_result = std::move(a_result)]() {
				logger::debug("Prompt returned: {}", !a_result ? "cancelled" : (a_result->empty() ? "empty name" : "new name"));
				if (a_result) {  // an empty name restores the default name
					std::string err;
					std::string note;
					if (!Renamer::Apply(t, *a_result, err, note)) {
						Refuse(err);
					} else if (!note.empty()) {
						RE::SendHUDMessage::ShowHUDMessage(note.c_str());
					}
				}
				g_busy = false;
			});
		};
		if (Config::Get().gameInput) {
			GamePrompt::Show(target->currentName, std::move(done));  // falls back to the window box if it can't draw
		} else {
			TextPrompt::Show(target->currentName, std::move(done));
		}
	}

	void UpdateMcmInputMode();
	int  g_mcmController = -1;  // last input mode sent to the MCM page: -1 none, 0 keyboard, 1 controller

	class InputSink : public RE::BSTEventSink<RE::InputEvent*>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
		{
			if (!a_events) {
				return RE::BSEventNotifyControl::kContinue;
			}
			const auto& cfg = Config::Get();

			// The Gamepad setting lives in the Journal too (Settings > Controls): when it changes there, update the
			// MCM page before it is opened, instead of on the next Journal opening.
			if (auto* ui = RE::UI::GetSingleton(); ui && ui->IsMenuOpen(RE::JournalMenu::MENU_NAME)) {
				auto* input = RE::BSInputDeviceManager::GetSingleton();
				if (input && g_mcmController != (input->IsGamepadEnabled() ? 1 : 0)) {
					UpdateMcmInputMode();
				}
			}

			for (auto* e = *a_events; e; e = e->next) {
				auto* btn = e->AsButtonEvent();
				if (!btn || !btn->IsDown()) {
					continue;
				}
				const auto device = btn->GetDevice();
				const auto code = btn->GetIDCode();
				const bool pad = device == RE::INPUT_DEVICE::kGamepad;
				if (device != RE::INPUT_DEVICE::kKeyboard && !pad) {
					continue;
				}
				// In-menu box open: Enter / A accept, Esc / B cancel (the menu's own handling of them is blocked by its hook).
				if (GamePrompt::IsOpen()) {
					const auto padCode = pad ? Config::GamepadCode(code) : 0;
					if ((!pad && (code == 0x1C || code == 0x9C)) || padCode == 276) {  // Enter, keypad Enter, A
						GamePrompt::Accept();
					} else if ((!pad && code == 0x01) || padCode == 277) {  // Esc, B
						GamePrompt::Cancel();
					}
					continue;
				}

				bool hotkey = false;
				if (pad) {
					continue;  // the controller button is handled in MenuControlsHook, before the menu sees it
				} else if (code == cfg.key) {
					bool shift = false, ctrl = false, alt = false;
					TextPrompt::GetModifierState(shift, ctrl, alt);
					hotkey = (shift == cfg.shift) && (ctrl == cfg.ctrl) && (alt == cfg.alt);
					logger::debug("Hotkey seen: mods(shift={} ctrl={} alt={}) ok={}", shift, ctrl, alt, hotkey);
				}
				if (!hotkey) {
					continue;
				}

				auto*      ui = RE::UI::GetSingleton();
				const bool invOpen = ui && ui->IsMenuOpen(RE::InventoryMenu::MENU_NAME);
				const bool consoleOpen = ui && ui->IsMenuOpen(RE::Console::MENU_NAME);
				logger::debug("Rename {} pressed: inventoryOpen={} busy={} boxOpen={}", pad ? "button" : "key", invOpen, g_busy.load(), TextPrompt::IsOpen());
				if (!invOpen || consoleOpen) {
					continue;
				}
				if (cfg.debug && !g_dumpedThisOpening.exchange(true)) {
					MenuDump::Queue();
				}
				if (g_busy) {
					// A box is already open (maybe hidden behind the game): bring it back instead of ignoring the key.
					TextPrompt::BringToFront();
					continue;
				}
				BeginRename();
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	void ApplyLogLevel()
	{
		spdlog::default_logger()->set_level(Config::Get().debug ? spdlog::level::debug : spdlog::level::info);
	}

	// The MCM page shows the keyboard options or the controller button, whichever is in use: a hidden toggle
	// (bUsingController) drives the page's groups, and is set here through MCM Helper's Papyrus API each time the
	// Journal opens, before the page is drawn, and again when the Gamepad setting changes while the Journal is open. Without MCM Helper or the esp, nothing is called.
	void UpdateMcmInputMode()
	{
		auto* data = RE::TESDataHandler::GetSingleton();
		if (!data || !data->LookupModByName("InventoryRenamer.esp")) {
			return;
		}
		auto* input = RE::BSInputDeviceManager::GetSingleton();
		auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
		if (!input || !vm) {
			return;
		}
		const bool controller = input->IsGamepadEnabled();
		g_mcmController = controller ? 1 : 0;
		RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
		auto* args = RE::MakeFunctionArguments(RE::BSFixedString("InventoryRenamer"), RE::BSFixedString("bUsingController:General"), static_cast<bool>(controller));
		const bool sent = vm->DispatchStaticCall("MCM", "SetModSettingBool", args, none);
		logger::debug("MCM: input mode {} ({})", controller ? "controller" : "keyboard", sent ? "sent" : "MCM Helper not found");
	}

	// Closing the Inventory while the box is open cancels the box, so nothing is left hanging.
	// Closing the Journal (where the MCM lives) re-reads the settings, so MCM changes apply right away.
	class MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
		{
			if (a_event && a_event->opening && a_event->menuName == RE::InventoryMenu::MENU_NAME) {
				g_dumpedThisOpening = false;
				Hint::Install();
			}
			if (a_event && !a_event->opening && a_event->menuName == RE::InventoryMenu::MENU_NAME && TextPrompt::IsOpen()) {
				logger::debug("Inventory closed while the rename box was open: cancelling it");
				TextPrompt::Cancel();
			}
			if (a_event && !a_event->opening && a_event->menuName == RE::InventoryMenu::MENU_NAME && GamePrompt::IsOpen()) {
				GamePrompt::Abandon();
			}
			if (a_event && a_event->opening && a_event->menuName == RE::JournalMenu::MENU_NAME) {
				UpdateMcmInputMode();
			}
			if (a_event && !a_event->opening && a_event->menuName == RE::JournalMenu::MENU_NAME) {
				SKSE::GetTaskInterface()->AddTask([]() {
					Config::Load();
					ApplyLogLevel();
					for (const auto& w : Config::TakeWarnings()) {
						const auto msg = "Inventory Renamer: " + w;
						logger::warn("{}", msg);
						RE::SendHUDMessage::ShowHUDMessage(msg.c_str());
					}
				});
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	// The controller button has to be taken away from the menu, or the game acts on it as well (Start opens the
	// main menu, Back switches to Magic in SkyUI...). MenuControls is the game's first stop for menu input, so its
	// ProcessEvent is hooked: when the button renames, its events (press, hold, release) are blanked there.
	// When nothing can be renamed (potion highlighted, category list...) the button keeps its normal job.
	struct MenuControlsHook
	{
		static inline bool g_swallowing = false;  // from a press we used until its release

		static void Blank(RE::ButtonEvent* a_btn)
		{
			a_btn->SetUserEvent(RE::BSFixedString(""));
			a_btn->SetIDCode(0xFF);
		}

		static bool WantsButton()
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui || !ui->IsMenuOpen(RE::InventoryMenu::MENU_NAME) || ui->IsMenuOpen(RE::Console::MENU_NAME)) {
				return false;
			}
			if (GamePrompt::IsOpen() || TextPrompt::IsOpen() || g_busy) {
				return false;
			}
			return Renamer::CanRename();
		}

		// ---- MCM key binding on our page: Esc / B cancel, wrong device refused.
		// SkyUI's "press a key" dialog (SKSE remap mode) binds whatever comes next, Esc and B included. While it waits
		// on one of our options, an Esc or B press, or a press the option can't use (a controller button or mouse
		// button for the keyboard Key, a keyboard key, mouse button or A for the Controller button), is turned into a
		// press of the key the option already has, so the binding stays as it was. Other mods' pages are not touched.

		static constexpr std::string_view kMcmTitle = "INVENTORY RENAMER";  // SkyUI upper-cases the page's displayName

		struct RemapOption
		{
			double value = -1.0;      // its current SKSE key code
			bool   keyboard = false;  // the keyboard Key (else the Controller button)
		};

		// The keymap option being bound on our MCM page, from SkyUI's config panel in the Journal. value -1 on any
		// other mod's page, or if the panel can't be read.
		static RemapOption CurrentRemapOption()
		{
			auto* ui = RE::UI::GetSingleton();
			auto  journal = ui ? ui->GetMenu(RE::JournalMenu::MENU_NAME) : nullptr;
			if (!journal || !journal->uiMovie) {
				return {};
			}
			RE::GFxValue panel, title, index, list, entries, entry, value, text;
			if (!journal->uiMovie->GetVariable(&panel, "_root.ConfigPanelFader.configPanel") || panel.IsUndefined() ||
				!panel.GetMember("_titleText", &title) || !title.IsString() || !title.GetString() ||
				std::string_view(title.GetString()) != kMcmTitle ||  // other mods' pages: left alone
				!panel.GetMember("_currentRemapOption", &index) || !index.IsNumber() || index.GetNumber() < 0 ||
				!panel.GetMember("_optionsList", &list) || list.IsUndefined() ||
				!list.GetMember("entryList", &entries) || !entries.IsArray() ||
				!entries.GetElement(static_cast<std::uint32_t>(index.GetNumber()), &entry) || entry.IsUndefined() ||
				!entry.GetMember("numValue", &value) || !value.IsNumber()) {
				return {};
			}
			// Our two keymap options: "Key" (keyboard) and "Controller button" (config.json).
			const bool keyboard = entry.GetMember("text", &text) && text.IsString() && text.GetString() &&
			                      std::string_view(text.GetString()) == "Key";
			return { value.GetNumber(), keyboard };
		}

		static void CancelRemapKeys(RE::InputEvent* a_events)
		{
			for (auto* e = a_events; e; e = e->next) {
				auto* btn = e->AsButtonEvent();
				if (!btn || !btn->IsDown()) {
					continue;
				}
				const auto device = btn->GetDevice();
				const bool esc = device == RE::INPUT_DEVICE::kKeyboard && btn->GetIDCode() == 0x01;
				const bool b = device == RE::INPUT_DEVICE::kGamepad && btn->GetIDCode() == 0x2000;
				const bool pad = device == RE::INPUT_DEVICE::kGamepad;
				const bool keyOrMouse = device == RE::INPUT_DEVICE::kKeyboard || device == RE::INPUT_DEVICE::kMouse;
				if (!esc && !b && !pad && !keyOrMouse) {
					continue;
				}
				const auto option = CurrentRemapOption();
				if (option.value == -1.0) {
					continue;  // not our page
				}
				// A (0x1000) can't be the Controller button: it accepts the rename box.
				const bool wrong = option.keyboard ? !(device == RE::INPUT_DEVICE::kKeyboard)
				                                   : (keyOrMouse || btn->GetIDCode() == 0x1000);
				if (!esc && !b && !wrong) {
					continue;  // a press this option can use: bind it
				}
				const auto current = static_cast<long>(option.value);
				logger::debug("Key binding: {} pressed while binding {}, option's current key {}",
					esc ? "Esc" : (b ? "B" : "an unusable input"), option.keyboard ? "the key" : "the button", current);
				if (current <= 0) {
					continue;  // nothing to keep (unbound option, or the panel couldn't be read)
				}
				const auto code = static_cast<std::uint32_t>(current);
				if (code < 256) {
					btn->device = RE::INPUT_DEVICE::kKeyboard;
					btn->SetIDCode(code);
				} else if (code < 266) {
					btn->device = RE::INPUT_DEVICE::kMouse;
					btn->SetIDCode(code - 256);
				} else if (const auto mask = Config::GamepadMask(code)) {
					btn->device = RE::INPUT_DEVICE::kGamepad;
					btn->SetIDCode(mask);
				}
			}
		}

		static RE::BSEventNotifyControl thunk(RE::MenuControls* a_this, RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>* a_source)
		{
			if (a_this && a_this->GetRuntimeData().remapMode) {
				if (a_events) {
					CancelRemapKeys(*a_events);
				}
				return func(a_this, a_events, a_source);
			}
			const auto button = Config::Get().gamepadButton;
			for (auto* e = a_events ? *a_events : nullptr; e && button != 0; e = e->next) {
				auto* btn = e->AsButtonEvent();
				if (!btn || btn->GetDevice() != RE::INPUT_DEVICE::kGamepad || Config::GamepadCode(btn->GetIDCode()) != button) {
					continue;
				}
				if (btn->IsDown()) {
					g_swallowing = WantsButton();
					logger::debug("Rename button pressed: renaming={}", g_swallowing);
					if (g_swallowing) {
						if (Config::Get().debug && !g_dumpedThisOpening.exchange(true)) {
							MenuDump::Queue();
						}
						BeginRename();
					}
				}
				if (g_swallowing) {
					if (btn->IsUp()) {
						g_swallowing = false;
					}
					Blank(btn);
				}
			}
			return func(a_this, a_events, a_source);
		}
		static inline REL::Relocation<decltype(thunk)> func;

		static void Install()
		{
			REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_MenuControls[0] };
			func = vtbl.write_vfunc(0x1, thunk);
			logger::info("Controller: menu input hook installed");
		}
	};

	InputSink g_inputSink;
	MenuSink  g_menuSink;

	void InitLogger()
	{
		auto path = SKSE::log::log_directory();
		if (!path) return;
		*path /= "InventoryRenamer.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log = std::make_shared<spdlog::logger>("global log", std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::debug);
		spdlog::set_default_logger(std::move(log));
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (a_msg->type == SKSE::MessagingInterface::kDataLoaded) {
			if (auto* mgr = RE::BSInputDeviceManager::GetSingleton()) {
				mgr->AddEventSink(&g_inputSink);
			}
			if (auto* ui = RE::UI::GetSingleton()) {
				ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_menuSink);
			}
			logger::info("Ready: input and menu listeners registered");
			Config::OnDataLoaded();
			ApplyLogLevel();
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	InitLogger();
	logger::info("InventoryRenamer {} loading, game runtime {}", SKSE::PluginDeclaration::GetSingleton()->GetVersion().string("."),
		a_skse->RuntimeVersion().string("."));
	Config::Load();
	ApplyLogLevel();
	if (Config::Get().debug) {
		logger::info("Debug logging is on (turn it off with Debug = false in InventoryRenamer.ini, or in the MCM)");
	}
	GamePrompt::InstallHook();
	MenuControlsHook::Install();
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
