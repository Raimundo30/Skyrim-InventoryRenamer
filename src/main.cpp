#include "PCH.h"
#include "Config.h"
#include "Rename.h"
#include "TextPrompt.h"

namespace
{
	std::atomic_bool g_promptOpen{ false };
	bool             g_shift{ false };
	bool             g_ctrl{ false };
	bool             g_alt{ false };

	void BeginRename()
	{
		std::string err;
		const auto  target = Renamer::GetTarget(err);
		if (!target) {
			RE::SendHUDMessage::ShowHUDMessage(err.c_str());
			return;
		}

		g_promptOpen = true;
		const auto formID = target->formID;
		TextPrompt::Show(target->currentName, [formID](std::optional<std::string> a_result) {
			// Back to the game thread before touching any game state.
			SKSE::GetTaskInterface()->AddTask([formID, a_result = std::move(a_result)]() {
				if (a_result && !a_result->empty()) {
					std::string err;
					if (!Renamer::Apply(formID, *a_result, err)) {
						logger::warn("Rename failed: {}", err);
						RE::SendHUDMessage::ShowHUDMessage(err.c_str());
					}
				}
				g_promptOpen = false;
			});
		});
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

			static bool s_first = true;
			if (s_first) {
				s_first = false;
				logger::info("[diag] Input sink received its first event batch");
			}

			for (auto* e = *a_events; e; e = e->next) {
				auto* btn = e->AsButtonEvent();
				if (!btn) {
					continue;
				}

				// --- temporary diagnostics (first few events only) ---
				static int s_anyLogged = 0;
				if (s_anyLogged < 12 && btn->IsDown()) {
					++s_anyLogged;
					logger::info("[diag] ButtonEvent down: device={} code=0x{:X}", static_cast<std::uint32_t>(btn->GetDevice()), btn->GetIDCode());
				}

				if (btn->GetDevice() != RE::INPUT_DEVICE::kKeyboard) {
					continue;
				}
				const auto code = btn->GetIDCode();

				// track modifiers
				const bool pressed = btn->IsPressed();
				if (code == 0x2A || code == 0x36) g_shift = pressed;
				if (code == 0x1D || code == 0x9D) g_ctrl = pressed;
				if (code == 0x38 || code == 0xB8) g_alt = pressed;

				static int s_keyLogged = 0;
				if (s_keyLogged < 40 && btn->IsDown()) {
					++s_keyLogged;
					auto* ui0 = RE::UI::GetSingleton();
					const bool invOpen = ui0 && ui0->IsMenuOpen(RE::InventoryMenu::MENU_NAME);
					logger::info("[diag] Key down: code=0x{:X} hotkey=0x{:X} mods(shift={} ctrl={} alt={}) wantMods({} {} {}) inventoryOpen={} promptOpen={}",
						code, cfg.key, g_shift, g_ctrl, g_alt, cfg.shift, cfg.ctrl, cfg.alt, invOpen, g_promptOpen.load());
				}

				if (code != cfg.key || !btn->IsDown()) continue;
				if (g_shift != cfg.shift || g_ctrl != cfg.ctrl || g_alt != cfg.alt) continue;
				if (g_promptOpen) continue;

				auto* ui = RE::UI::GetSingleton();
				if (!ui || !ui->IsMenuOpen(RE::InventoryMenu::MENU_NAME) || ui->IsMenuOpen(RE::Console::MENU_NAME)) continue;

				logger::info("Hotkey pressed in Inventory");
				BeginRename();
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	};

	InputSink g_sink;

	void InitLogger()
	{
		auto path = SKSE::log::log_directory();
		if (!path) return;
		*path /= "InventoryRenamer.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log = std::make_shared<spdlog::logger>("global log", std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (a_msg->type == SKSE::MessagingInterface::kDataLoaded) {
			if (auto* mgr = RE::BSInputDeviceManager::GetSingleton()) {
				mgr->AddEventSink(&g_sink);
				logger::info("Input sink registered");
			}
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	InitLogger();
	logger::info("InventoryRenamer loading, game runtime {}", a_skse->RuntimeVersion().string("."));
	Config::Load();
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
