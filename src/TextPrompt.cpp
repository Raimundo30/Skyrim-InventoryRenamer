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
		struct State
		{
			HWND                         edit{ nullptr };
			std::optional<std::wstring>  result;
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

		LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l)
		{
			auto* st = reinterpret_cast<State*>(GetWindowLongPtrW(h, GWLP_USERDATA));
			switch (m) {
			case WM_NCCREATE:
				SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
				break;
			case WM_ACTIVATE:
				if (LOWORD(w) != WA_INACTIVE && st && st->edit) SetFocus(st->edit);
				break;
			case WM_CLOSE:
				if (st) st->result.reset();
				DestroyWindow(h);
				return 0;
			case WM_DESTROY:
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
				wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512))  /* IDC_ARROW, wide version */;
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
			HWND  hwnd = CreateWindowExW(WS_EX_TOPMOST, kClass, L"Rename item", WS_POPUP | WS_CAPTION | WS_SYSMENU,
				x, y, W, H, nullptr, nullptr, inst, &st);
			if (!hwnd) {
				a_done(std::nullopt);
				return;
			}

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

			ShowWindow(hwnd, SW_SHOW);
			SetForegroundWindow(hwnd);
			SetFocus(st.edit);

			MSG msg;
			while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
				if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
					wchar_t buf[256]{};
					GetWindowTextW(st.edit, buf, 255);
					st.result = std::wstring(buf);
					DestroyWindow(hwnd);
					continue;
				}
				if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
					st.result.reset();
					DestroyWindow(hwnd);
					continue;
				}
				TranslateMessage(&msg);
				DispatchMessageW(&msg);
			}

			if (a_owner) SetForegroundWindow(a_owner);
			a_done(st.result ? std::optional<std::string>(ToAnsi(*st.result)) : std::nullopt);
		}
	}

	void Show(std::string a_initial, Callback a_done)
	{
		const HWND a_owner = GetForegroundWindow();
		std::thread([a_owner, init = std::move(a_initial), done = std::move(a_done)]() mutable {
			Run(a_owner, std::move(init), std::move(done));
		}).detach();
	}
}
