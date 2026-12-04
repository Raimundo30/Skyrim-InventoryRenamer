#include "PCH.h"
#include "TextPrompt.h"

// Windows API is only used in this file, and must come after CommonLib (included through PCH.h).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

namespace TextPrompt
{
	namespace
	{
		constexpr UINT     WM_APP_FOCUS = WM_APP + 1;
		constexpr UINT_PTR FOCUS_TIMER = 1;
		constexpr UINT     FOCUS_CHECK_MS = 1500;

		std::atomic<HWND> g_hwnd{ nullptr };

		struct State
		{
			HWND                        owner{ nullptr };
			HWND                        edit{ nullptr };
			std::optional<std::wstring> result;
			bool                        everActive{ false };
			bool                        closing{ false };
			bool                        warnedNoFocus{ false };
		};

		std::wstring ToWide(const std::string& s)
		{
			if (s.empty()) return {};
			const int n = MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, nullptr, 0);
			std::wstring w(static_cast<std::size_t>(n > 0 ? n - 1 : 0), L'\0');
			if (n > 1) MultiByteToWideChar(CP_ACP, 0, s.c_str(), -1, w.data(), n);
			return w;
		}

		std::string ToAnsi(const std::wstring& w)
		{
			if (w.empty()) return {};
			const int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
			std::string s(static_cast<std::size_t>(n > 0 ? n - 1 : 0), '\0');
			if (n > 1) WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
			return s;
		}

		// Must run on the box's own thread. Because the box is owned by the game window, Windows links the
		// two threads' input, which is what lets this take the focus from the game reliably.
		void TakeFocus(HWND a_hwnd, State* a_st)
		{
			ShowWindow(a_hwnd, SW_SHOW);
			BringWindowToTop(a_hwnd);
			SetForegroundWindow(a_hwnd);
			SetActiveWindow(a_hwnd);
			if (a_st && a_st->edit) {
				SetFocus(a_st->edit);
			}
		}

		void Finish(HWND a_hwnd, State* a_st, std::optional<std::wstring> a_result, const char* a_why)
		{
			if (!a_st || a_st->closing) {
				return;
			}
			a_st->closing = true;
			a_st->result = std::move(a_result);
			logger::debug("Rename box: {}", a_why);
			DestroyWindow(a_hwnd);
		}

		LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l)
		{
			auto* st = reinterpret_cast<State*>(GetWindowLongPtrW(h, GWLP_USERDATA));
			switch (m) {
			case WM_NCCREATE:
				SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
				break;
			case WM_ACTIVATE:
				if (!st) break;
				if (LOWORD(w) != WA_INACTIVE) {
					st->everActive = true;
					if (st->edit) SetFocus(st->edit);
				} else if (st->everActive) {
					// Clicked back into the game or Alt+Tabbed away: cancel instead of leaving a hidden box open.
					Finish(h, st, std::nullopt, "lost focus, cancelled");
				}
				break;
			case WM_TIMER:
				if (st && w == FOCUS_TIMER) {
					KillTimer(h, FOCUS_TIMER);
					if (GetForegroundWindow() != h && !st->warnedNoFocus) {
						st->warnedNoFocus = true;
						logger::warn("Rename box could not take the focus. If the game runs in exclusive fullscreen, switch to borderless window.");
						TakeFocus(h, st);
					}
				}
				return 0;
			case WM_APP_FOCUS:
				TakeFocus(h, st);
				return 0;
			case WM_CLOSE:
				Finish(h, st, std::nullopt, "closed, cancelled");
				return 0;
			case WM_DESTROY:
				g_hwnd = nullptr;
				PostQuitMessage(0);
				return 0;
			default:
				break;
			}
			return DefWindowProcW(h, m, w, l);
		}

		void Run(HWND a_owner, std::string a_initial, Callback a_done)
		{
			static const wchar_t* kClass = L"InventoryRenamerPrompt";
			static std::once_flag once;
			HINSTANCE             inst = GetModuleHandleW(nullptr);
			std::call_once(once, [&] {
				WNDCLASSEXW wc{};
				wc.cbSize = sizeof(wc);
				wc.lpfnWndProc = WndProc;
				wc.hInstance = inst;
				wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // IDC_ARROW
				wc.hbrBackground = reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
				wc.lpszClassName = kClass;
				RegisterClassExW(&wc);
			});

			constexpr int W = 420, H = 125;
			RECT          r{ 0, 0, 1280, 720 };
			if (a_owner) GetWindowRect(a_owner, &r);
			const int x = r.left + ((r.right - r.left) - W) / 2;
			const int y = r.top + ((r.bottom - r.top) - H) / 2;

			State st;
			st.owner = a_owner;
			// Owned by the game window: stays above it, and Windows links the two threads' input.
			HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, kClass, L"Rename item", WS_POPUP | WS_CAPTION | WS_SYSMENU,
				x, y, W, H, a_owner, nullptr, inst, &st);
			if (!hwnd) {
				logger::error("Rename box: CreateWindowEx failed (Windows error {})", GetLastError());
				a_done(std::nullopt);
				return;
			}
			g_hwnd = hwnd;

			const auto font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
			const auto wInit = ToWide(a_initial);

			st.edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", wInit.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
				10, 12, W - 36, 26, hwnd, nullptr, inst, nullptr);
			HWND label = CreateWindowExW(0, L"STATIC", L"Enter = OK     Esc = Cancel", WS_CHILD | WS_VISIBLE,
				10, 48, W - 36, 18, hwnd, nullptr, inst, nullptr);
			SendMessageW(st.edit, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
			SendMessageW(label, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
			SendMessageW(st.edit, EM_SETLIMITTEXT, 200, 0);
			SendMessageW(st.edit, EM_SETSEL, 0, -1);

			TakeFocus(hwnd, &st);
			SetTimer(hwnd, FOCUS_TIMER, FOCUS_CHECK_MS, nullptr);
			logger::debug("Rename box: opened (has focus: {})", GetForegroundWindow() == hwnd);

			MSG msg;
			while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
				if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
					wchar_t buf[256]{};
					GetWindowTextW(st.edit, buf, 255);
					Finish(hwnd, &st, std::wstring(buf), "Enter pressed");
					continue;
				}
				if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
					Finish(hwnd, &st, std::nullopt, "Esc pressed, cancelled");
					continue;
				}
				TranslateMessage(&msg);
				DispatchMessageW(&msg);
			}

			if (a_owner) SetForegroundWindow(a_owner);
			a_done(st.result ? std::optional<std::string>(ToAnsi(*st.result)) : std::nullopt);
		}
	}

	bool IsOpen()
	{
		return g_hwnd.load() != nullptr;
	}

	void BringToFront()
	{
		if (auto h = g_hwnd.load()) {
			PostMessageW(h, WM_APP_FOCUS, 0, 0);
		}
	}

	void Cancel()
	{
		if (auto h = g_hwnd.load()) {
			PostMessageW(h, WM_CLOSE, 0, 0);
		}
	}

	void GetModifierState(bool& a_shift, bool& a_ctrl, bool& a_alt)
	{
		a_shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
		a_ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
		a_alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
	}

	void Show(std::string a_initial, Callback a_done)
	{
		const HWND owner = GetForegroundWindow();
		std::thread([owner, init = std::move(a_initial), done = std::move(a_done)]() mutable {
			Run(owner, std::move(init), std::move(done));
		}).detach();
	}
}
