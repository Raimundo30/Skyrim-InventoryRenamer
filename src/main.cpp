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

	class InputSink : public RE::BSTEventSink<RE::InputEvent*>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
		{
			if (!a_events) {
				return RE::BSEventNotifyControl::kContinue;
			}
			const auto& cfg = Config::Get();

			for (auto* e = *a_events; e; e = e->next) {
				auto* btn = e->AsButtonEvent();
				if (!btn || btn->GetDevice() != RE::INPUT_DEVICE::kKeyboard) {
					continue;
				}
				// In-menu box open: Enter / Esc finish it (the menu's own handling of them is blocked by its hook).
				if (GamePrompt::IsOpen()) {
					if (btn->IsDown()) {
						const auto code = btn->GetIDCode();
						if (code == 0x1C || code == 0x9C) {  // Enter, keypad Enter
							GamePrompt::Accept();
						} else if (code == 0x01) {  // Esc
							GamePrompt::Cancel();
						}
					}
					continue;
				}
				if (btn->GetIDCode() != cfg.key || !btn->IsDown()) {
					continue;
				}

				bool shift = false, ctrl = false, alt = false;
				TextPrompt::GetModifierState(shift, ctrl, alt);

				auto*      ui = RE::UI::GetSingleton();
				const bool invOpen = ui && ui->IsMenuOpen(RE::InventoryMenu::MENU_NAME);
				const bool consoleOpen = ui && ui->IsMenuOpen(RE::Console::MENU_NAME);
				const bool modsOk = (shift == cfg.shift) && (ctrl == cfg.ctrl) && (alt == cfg.alt);
				logger::debug("Hotkey seen: mods(shift={} ctrl={} alt={}) ok={} inventoryOpen={} busy={} boxOpen={}",
					shift, ctrl, alt, modsOk, invOpen, g_busy.load(), TextPrompt::IsOpen());

				if (!modsOk || !invOpen || consoleOpen) {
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

	// Closing the Inventory while the box is open cancels the box, so nothing is left hanging.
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
			return RE::BSEventNotifyControl::kContinue;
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
	if (Config::Get().debug) {
		spdlog::default_logger()->set_level(spdlog::level::debug);
		logger::info("Debug logging is on (set Debug = false in InventoryRenamer.ini to turn it off)");
	}
	GamePrompt::InstallHook();
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
