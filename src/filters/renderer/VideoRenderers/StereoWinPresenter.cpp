/*
 * MPC-3D: Windows (DXGI 1.2) stereo presenter.
 *
 * The renderer (EVR-CP on a D3D9Ex device) draws the left and the right eye into two shared D3DFMT_A8R8G8B8 textures.
 * This class opens them on a D3D11 device of the same adapter and copies them into the two array slices of a flip-model
 * swap chain with Stereo = TRUE. Where the driver offers DXGI stereo display modes (AMD Adrenalin, Intel; not NVIDIA) it sends
 * the HDMI 1.4a 3D InfoFrame itself while such a mode is on, and the TV switches to frame packed 3D.
 *
 * Fullscreen: a popup window over the monitor gets the swap chain, which is put into DXGI exclusive fullscreen on the output
 * with the stereo display mode that fits the video (1920x1080 @ 23.976 / 24 for film, else 1280x720 @ 50 / 59.94 / 60).
 * Windowed: a child window over the renderer's window shows the left eye in 2D, or both eyes when Windows' own "3D display
 * mode" is on (IDXGIFactory2::IsWindowedStereoEnabled).
 */

#include "stdafx.h"
#include "StereoWinPresenter.h"
#include "IAllocatorPresenter.h"
#include <d3d11.h>
#include <dxgi1_2.h>
#include <atlbase.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <vector>
#include <string>
#include <cmath>
#include "apps/mplayerc/mpc_messages.h"
#include "DSUtil/NV3DProfile.h"

namespace
{
	const wchar_t g_szStereoClass[] = L"MPC3DStereoWindow";
	std::atomic<HWND> g_hScreenWnd { nullptr }; // see GetScreenWindow()
	std::atomic<bool> g_bPlayerFullscreen { false };
	std::atomic<bool> g_bExclusive { false };
	std::atomic<bool> g_bHold { false };
	bool (*g_pfnWasOnMonitor)(HWND, LPCWSTR) = nullptr;
	std::atomic<unsigned> g_nPlayerFullscreenEntries { 0 }; // counts every time the player goes fullscreen
	const UINT WM_WS_TAKEFOCUS = WM_APP + 0x3D7;
	const UINT_PTR TIMER_ORDER = 3; // borderless 3D: is the 3D screen still in front of the player's own window
	const UINT_PTR TIMER_FOREGROUND = 2; // borderless 3D: another program is active, where is its window

	// messages to the UI thread (posted / sent to the child window)
	const UINT WM_WS_APPLY   = WM_APP + 0x3D5; // bring the windows and the swap chain to the wanted state
	const UINT WM_WS_DESTROY = WM_APP + 0x3D6; // leave fullscreen, release everything, destroy the windows

	double ModeRate(const DXGI_MODE_DESC1& m)
	{
		return m.RefreshRate.Denominator ? (double)m.RefreshRate.Numerator / m.RefreshRate.Denominator : 0.0;
	}

	bool SameMode(const DXGI_MODE_DESC1& a, const DXGI_MODE_DESC1& b)
	{
		return a.Width == b.Width && a.Height == b.Height
			   && (UINT64)a.RefreshRate.Numerator * b.RefreshRate.Denominator == (UINT64)b.RefreshRate.Numerator * a.RefreshRate.Denominator;
	}

	typedef HRESULT (WINAPI *PFN_CreateDXGIFactory1)(REFIID, void**);
}

struct CWinStereoPresenter::Impl
{
	enum Kind { KindNone, KindMono, KindWindowedStereo, KindFullscreen };

	// ---- what the renderer thread asks for
	std::mutex          m_wantLock;
	Params              m_want;
	std::atomic<bool>   m_bPending { false };
	std::atomic<bool>   m_bFailed  { false };  // the D3D11 side can not be used (no device on the adapter): the renderer shows 2D
	std::atomic<bool>   m_bFSLost  { false };  // Present() saw the fullscreen state go away (alt-tab, display change)
	std::atomic<bool>   m_bDeviceLost { false }; // Present() saw the device removed or reset (a dropped link): Apply() makes it again
	std::atomic<LONG>   m_bufW { 0 };
	std::atomic<LONG>   m_bufH { 0 };
	std::atomic<bool>   m_bInFullscreen { false };
	std::atomic<bool>   m_bWanted { false };   // Create() was called and Destroy() was not
	HWND                m_hWndVideoReq = nullptr;

	// ---- state owned by the UI thread, guarded by m_lock (Present() only try-locks it)
	std::mutex          m_lock;
	DWORD               m_dwUIThread = 0;
	bool                m_bNvidia = false;         // the display is on an NVIDIA card: no Windows stereo there, Windows' 3D display mode is left alone
	bool                m_bKeepNotified = false;   // the main window was told about the display mode change (see KeepWindows)
	HWND                m_hWndVideo  = nullptr;
	HWND                m_hWndChild  = nullptr; // windowed swap chain window (child of the renderer window)
	HWND                m_hWndPopup  = nullptr; // fullscreen swap chain window (popup over the monitor)

	HMODULE             m_hD3D11 = nullptr;
	HMODULE             m_hDXGI  = nullptr;
	PFN_D3D11_CREATE_DEVICE m_pfnCreateDevice = nullptr;
	PFN_CreateDXGIFactory1  m_pfnCreateFactory = nullptr;

	CComPtr<IDXGIFactory2>       m_pFactory;
	CComPtr<IDXGIAdapter1>       m_pAdapter;
	CComPtr<ID3D11Device>        m_pDev;
	CComPtr<ID3D11DeviceContext> m_pCtx;
	CComPtr<ID3D11Query>         m_pQuery;
	LUID                         m_luid = {};

	// the monitor is told apart by its device name: the HMONITOR may change with a display mode change, which must not look like a move
	std::wstring                 m_strDevice;
	std::wstring                 m_strDeviceNoticed;
	CComPtr<IDXGIOutput1>        m_pOutput;
	std::vector<DXGI_MODE_DESC1> m_modes; // the stereo display modes of the output
	bool                         m_bFakeStereo = false; // diagnostics only (environment variable MPC3D_WS_TEST): plain modes, mono swap chain, to try the window handling without a stereo display

	CComPtr<IDXGISwapChain1>     m_pSC;
	Kind                         m_kind = KindNone;
	DXGI_MODE_DESC1              m_mode = {};
	UINT                         m_scW = 0, m_scH = 0;
	bool                         m_scStereo = false;
	bool                         m_bPrevFullscreen = false;
	bool                         m_bFSSuppressed = false; // fullscreen was lost or refused: stay windowed until the player's fullscreen changes
	unsigned m_nFullscreenEntries = 0; // g_nPlayerFullscreenEntries at the last Apply()

	CComPtr<ID3D11Texture2D>     m_pTex[2];
	HANDLE                       m_hTex[2] = {};
	bool                         m_bPopupUsed = false; // the popup already carried a swap chain
	bool                         m_bOpenFailedLogged = false;

	// ---- Windows' "3D display mode": on only while the player is in stereo fullscreen
	CComPtr<IDXGIDisplayControl> m_pDispCtl;
	ULONGLONG            m_stereoOffUntil = 0;
	bool                 m_bWeEnabled = false;      // this player switched it on (and has to switch it off)
	bool                 m_bStereoWait = false;     // entering fullscreen: waiting for the stereo modes to appear
	ULONGLONG            m_stereoWaitStart = 0;
	UINT                 m_nWaitPolls = 0;

	// ---- borderless 3D: the popup covers the monitor with a windowed stereo swap chain and
	// Windows composes the desktop in stereo. No exclusive fullscreen, so 3D does not end when a window on another monitor gets the focus.
	// Where Windows offers no stereo for windows, the exclusive fullscreen is used. (Environment variable MPC3D_WS_EXCLUSIVE: always, to compare.)
	bool                 m_bBorderless = false;
	ULONGLONG            m_ullAltTab = 0;           // Alt+Tab was last seen then
	std::wstring         m_strModeSet;              // the monitor whose display mode was changed for it

	void RestoreMode()
	{
		if (!m_strModeSet.empty()) {
			const LONG ret = ChangeDisplaySettingsExW(m_strModeSet.c_str(), nullptr, nullptr, 0, nullptr);
			DLog(L"CWinStereoPresenter: desktop mode of %s given back: %d", m_strModeSet.c_str(), ret);
			m_strModeSet.clear();
		}
	}

	bool BuildBorderless(const DXGI_MODE_DESC1& mode)
	{
		// The desktop itself has to run at the rate of the video. Windows chose a mode when its 3D display mode went on.
		DEVMODEW cur = {};
		cur.dmSize = sizeof(cur);
		EnumDisplaySettingsW(m_strDevice.c_str(), ENUM_CURRENT_SETTINGS, &cur);
		const DWORD hz = (DWORD)ModeRate(mode); // 23.976 is listed as 23
		DLog(L"CWinStereoPresenter: borderless 3D: desktop is %ux%u @ %u Hz, wanted %ux%u @ %u Hz", cur.dmPelsWidth, cur.dmPelsHeight, cur.dmDisplayFrequency, mode.Width, mode.Height, hz);
		if (cur.dmPelsWidth != mode.Width || cur.dmPelsHeight != mode.Height || cur.dmDisplayFrequency != hz) {
			DEVMODEW dm = {};
			dm.dmSize = sizeof(dm);
			dm.dmPelsWidth = mode.Width;
			dm.dmPelsHeight = mode.Height;
			dm.dmDisplayFrequency = hz;
			dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
			const LONG ret = ChangeDisplaySettingsExW(m_strDevice.c_str(), &dm, nullptr, CDS_FULLSCREEN, nullptr);
			if (ret == DISP_CHANGE_SUCCESSFUL) {
				m_strModeSet = m_strDevice;
			}
			cur.dmSize = sizeof(cur);
			EnumDisplaySettingsW(m_strDevice.c_str(), ENUM_CURRENT_SETTINGS, &cur);
			DLog(L"CWinStereoPresenter: desktop mode change: %d, now %ux%u @ %u Hz", ret, cur.dmPelsWidth, cur.dmPelsHeight, cur.dmDisplayFrequency);
		}

		ShowWindow(m_hWndChild, SW_HIDE);
		// The next file can start while the user works on another monitor: that program stays active, or the player would get what is typed there.
		const HWND hFg = GetForegroundWindow();
		DWORD pidFg = 0;
		const bool bOther = hFg && GetWindowThreadProcessId(hFg, &pidFg) && pidFg != GetCurrentProcessId()
			&& MonitorFromWindow(hFg, MONITOR_DEFAULTTONEAREST) != MonitorFromWindow(m_hWndVideo, MONITOR_DEFAULTTONEAREST);
		SetWindowPos(m_hWndPopup, HWND_TOPMOST, cur.dmPosition.x, cur.dmPosition.y, cur.dmPelsWidth, cur.dmPelsHeight, SWP_SHOWWINDOW | (bOther ? SWP_NOACTIVATE : 0));
		if (!bOther) {
			SetForegroundWindow(m_hWndPopup);
			SetFocus(m_hWndPopup);
		}

		if (FAILED(CreateSC(m_hWndPopup, mode.Width, mode.Height, !m_bFakeStereo, nullptr))) {
			return false;
		}
		// The player is not active then and gets no message when another program becomes active: look from the start.
		if (bOther) {
			DLog(L"CWinStereoPresenter: borderless 3D: process %u stays active on another monitor", pidFg);
			SetTimer(m_hWndPopup, TIMER_FOREGROUND, 250, nullptr);
		}
		SetTimer(m_hWndPopup, TIMER_ORDER, 250, nullptr);
		DXGI_SWAP_CHAIN_DESC1 d = {};
		m_pSC->GetDesc1(&d);
		DLog(L"CWinStereoPresenter: borderless 3D: buffers %ux%u stereo=%d, windowed stereo enabled %d", d.Width, d.Height, d.Stereo, m_pFactory->IsWindowedStereoEnabled());

		m_mode = mode;
		m_kind = KindFullscreen;
		m_bufW = (LONG)mode.Width;
		m_bufH = (LONG)mode.Height;
		m_bInFullscreen = true;
		g_hScreenWnd = m_hWndPopup;
		HoldSync(1500);
		m_nCorrections = 0;
		// how long a frame needs to the TV. Borderless: Windows takes what was sent at the start of the TV's next picture and shows it one picture
		// later, so 1 to 2 pictures (measured at the output). Fullscreen: 100 ms at 23.976 Hz with the queue (measured on Radeon graphics)
		m_llAdvance = (LONGLONG)((m_bBorderless ? 1.5 * FrameMs() : (double)STEREO3D_OFFSET_AMD_DEFAULT * FrameMs() / (1001.0 / 24)) * 10000);
		return true;
	}

	// The player's own fullscreen window is black in this mode. After the display had gone and come back it was once in front of the 3D
	// screen and covered the picture: put the 3D screen directly above it again (under menus and dialogs, nothing is activated).
	void CheckOrder(HWND hWnd)
	{
		if (!m_bBorderless || g_hScreenWnd != hWnd) {
			KillTimer(hWnd, TIMER_ORDER);
			return;
		}
		const HWND hRoot = GetAncestor(m_hWndVideo, GA_ROOT);
		for (HWND h = GetWindow(hRoot, GW_HWNDPREV); h; h = GetWindow(h, GW_HWNDPREV)) {
			if (h == hWnd) {
				return; // in front, as it should be
			}
		}
		if (!hRoot || hRoot == hWnd || GetEnvironmentVariableW(L"MPC3D_NO_FRONT", nullptr, 0)) { // (test only: leave it covered)
			return;
		}
		const HWND hAbove = GetWindow(hRoot, GW_HWNDPREV);
		const BOOL ok = SetWindowPos(hWnd, hAbove ? hAbove : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
		DLog(L"CWinStereoPresenter: borderless 3D: the player's own window was in front of the 3D screen, put back: %d", ok);
	}

	// Another program is active. On another monitor: 3D goes on. On this one: its window would be hidden behind the 3D screen, so 3D ends.
	void CheckForeground(HWND hWnd)
	{
		if (!m_bBorderless || g_hScreenWnd != hWnd) {
			KillTimer(hWnd, TIMER_FOREGROUND);
			return;
		}
		const HWND hFg = GetForegroundWindow();
		DWORD pid = 0;
		if (hFg) {
			GetWindowThreadProcessId(hFg, &pid);
		}
		if (!hFg) {
			return; // between two windows: look again
		}
		if (pid == GetCurrentProcessId()) {
			KillTimer(hWnd, TIMER_FOREGROUND);
			return;
		}
		WCHAR cls[64] = {};
		GetClassNameW(hFg, cls, 64);
		if (!_wcsicmp(cls, L"XamlExplorerHostIslandWindow") || !_wcsicmp(cls, L"MultitaskingViewFrame") || !_wcsicmp(cls, L"ForegroundStaging")) {
			m_ullAltTab = GetTickCount64();
			return; // Alt+Tab is still open
		}
		if (MonitorFromWindow(hFg, MONITOR_DEFAULTTONEAREST) != MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST)) {
			// This monitor's desktop has shrunk and its windows may count as being on the next one now: Alt+Tab to one of them ends 3D
			// (as in the NVIDIA mode, CMainFrame::NV3DCheckForeground).
			const bool bAltTab = GetTickCount64() - m_ullAltTab < 2000;
			m_ullAltTab = 0;
			if (!bAltTab || !g_pfnWasOnMonitor || !g_pfnWasOnMonitor(hFg, m_strDevice.c_str())) {
				return; // it may still move here, or another one may be chosen
			}
			DLog(L"CWinStereoPresenter: borderless 3D: Alt+Tab to a window that was on this monitor before 3D");
		}
		DLog(L"CWinStereoPresenter: borderless 3D: '%s' of process %u is active on this monitor, 3D ends", cls, pid);
		KillTimer(hWnd, TIMER_FOREGROUND);
		if (CWnd* pMain = AfxGetMainWnd()) {
			pMain->SendMessage(WM_WINSTEREO_FS, 2, 0); // the display mode changes back now
		}
		m_bFSLost = true;
		Apply();
	}

	static void StoreOwnerFlag(bool bOn)
	{
		HKEY hk = nullptr;
		if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\MPC-3D", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hk, nullptr) == ERROR_SUCCESS) {
			if (bOn) {
				DWORD pid = GetCurrentProcessId();
				RegSetValueExW(hk, L"WinStereoEnabledByPid", 0, REG_DWORD, (const BYTE*)&pid, sizeof(pid));
			} else {
				RegDeleteValueW(hk, L"WinStereoEnabledByPid");
			}
			RegCloseKey(hk);
		}
	}

	// switches Windows' 3D display mode on if it is off; the player remembers that it did (and writes it down for a crash)
	void EnableStereo()
	{
		if (!m_pDispCtl && m_pFactory) {
			m_pFactory->QueryInterface(__uuidof(IDXGIDisplayControl), (void**)&m_pDispCtl);
		}
		if (!m_pDispCtl) {
			DLog(L"CWinStereoPresenter: no IDXGIDisplayControl, Windows' 3D display mode is left as it is");
			return;
		}
		if (m_pDispCtl->IsStereoEnabled()) {
			DLog(L"CWinStereoPresenter: Windows' 3D display mode is already on (not ours)");
			return;
		}
		StoreOwnerFlag(true); // before the change: a crash in between still gets it switched off
		m_pDispCtl->SetStereoEnabled(TRUE);
		m_bWeEnabled = true;
		DLog(L"CWinStereoPresenter: Windows' 3D display mode switched ON by the player, now IsStereoEnabled=%d", m_pDispCtl->IsStereoEnabled());
	}

	void DisableStereo(const wchar_t* why)
	{
		if (!m_bWeEnabled) {
			if (!m_strModeSet.empty()) {
				RestoreMode();
				KeepWindows(false);
			}
			return;
		}
		m_bWeEnabled = false;
		m_bStereoWait = false;
		m_stereoOffUntil = GetTickCount64() + 1500;
		if (m_pDispCtl) {
			m_pDispCtl->SetStereoEnabled(FALSE);
			DLog(L"CWinStereoPresenter: Windows' 3D display mode switched OFF (%s), now IsStereoEnabled=%d", why, m_pDispCtl->IsStereoEnabled());
		}
		StoreOwnerFlag(false);
		RestoreMode();
		KeepWindows(false); // Windows' 3D display mode is off again
	}

	// UI thread: Present() holds m_lock while it is inside DXGI, and DXGI (fullscreen) sends messages to the window's thread from there. Waiting
	// for the lock without handling those sent messages deadlocked the player when fullscreen was left, so the wait dispatches them.
	std::unique_lock<std::mutex> LockUI()
	{
		std::unique_lock<std::mutex> lk(m_lock, std::defer_lock);
		while (!lk.try_lock()) {
			MSG msg;
			PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE); // dispatches the sent messages
			Sleep(1);
		}
		return lk;
	}

	~Impl()
	{
		StopWorker();
	}

	// ---------------------------------------------------------------- windows

	static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
	{
		if (msg == WM_NCCREATE) {
			SetWindowLongPtrW(hWnd, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lParam)->lpCreateParams);
			return DefWindowProcW(hWnd, msg, wParam, lParam);
		}
		Impl* p = (Impl*)GetWindowLongPtrW(hWnd, GWLP_USERDATA);
		if (msg == WM_NCDESTROY) {
			SetWindowLongPtrW(hWnd, GWLP_USERDATA, 0);
		}
		return p ? p->OnMessage(hWnd, msg, wParam, lParam) : DefWindowProcW(hWnd, msg, wParam, lParam);
	}

	LRESULT OnMessage(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
	{
		const bool bPopup = (hWnd == m_hWndPopup);

		switch (msg) {
			case WM_WS_APPLY:
				Apply();
				return 0;
			case WM_WS_DESTROY:
				DestroyAll();
				return 0;
			case WM_TIMER:
				if (wParam == TIMER_ORDER) {
					CheckOrder(hWnd);
					return 0;
				}
				if (wParam == TIMER_FOREGROUND) {
					CheckForeground(hWnd);
					return 0;
				}
				KillTimer(hWnd, wParam);
				Apply();
				return 0;
			case WM_ERASEBKGND:
				return 1;
			case WM_PAINT:
				ValidateRect(hWnd, nullptr);
				return 0;
		}

		if (!bPopup) {
			// the windowed picture window lets the mouse through to the renderer's window under it
			if (msg == WM_NCHITTEST) {
				return HTTRANSPARENT;
			}
			return DefWindowProcW(hWnd, msg, wParam, lParam);
		}

		// The fullscreen popup takes the focus (DXGI exclusive fullscreen ends when its window loses it), so the player's keys and
		// mouse arrive here: pass them on to the player's frame window, the same way the D3D fullscreen window does.
		HWND hRoot = GetAncestor(m_hWndVideo, GA_ROOT);
		switch (msg) {
			case WM_ACTIVATEAPP:
				if (m_bBorderless && g_hScreenWnd == hWnd) {
					DLog(L"CWinStereoPresenter: borderless 3D: the player is %s", wParam ? L"active again" : L"no longer active");
					if (!wParam) {
						// (also pressed and released since the last look)
						m_ullAltTab = (GetAsyncKeyState(VK_MENU) & 0x8001) && (GetAsyncKeyState(VK_TAB) & 0x8001) ? GetTickCount64() : 0;
						SetTimer(hWnd, TIMER_FOREGROUND, 250, nullptr);
					}
				}
				break;
			case WM_KILLFOCUS:
				// a control of the player's own window behind this one took the focus (a click on a bar): take it back, or the
				// fullscreen ends. Dialogs and other programs are left alone.
				if (g_hScreenWnd == hWnd && wParam && hRoot && GetAncestor((HWND)wParam, GA_ROOT) == hRoot && IsWindowEnabled(hRoot)) {
					DLog(L"CWinStereoPresenter: the player's window %p took the focus from the 3D screen, taking it back", (HWND)wParam);
					PostMessageW(hWnd, WM_WS_TAKEFOCUS, 0, 0);
				}
				break;
			case WM_WS_TAKEFOCUS:
				if (g_hScreenWnd == hWnd && GetForegroundWindow() == hRoot) {
					SetFocus(hWnd);
				}
				return 0;
			case WM_KEYDOWN: case WM_KEYUP: case WM_CHAR:
			case WM_SYSKEYDOWN: case WM_SYSKEYUP: case WM_SYSCHAR:
			case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
				if (hRoot) {
					PostMessageW(hRoot, msg, wParam, lParam); // the wheel keeps its screen coordinates
				}
				return 0;
			case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
			case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
			case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK:
			case WM_XBUTTONDOWN: case WM_XBUTTONUP: case WM_XBUTTONDBLCLK:
			case WM_MOUSEMOVE:
				if (hRoot) {
					POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
					ClientToScreen(hWnd, &pt);
					ScreenToClient(hRoot, &pt);
					PostMessageW(hRoot, msg, wParam, MAKELPARAM(pt.x, pt.y));
				}
				return 0;
			case WM_SETCURSOR:
				// the renderer's window knows whether the cursor is hidden
				if (!SendMessageW(m_hWndVideo, WM_SETCURSOR, (WPARAM)m_hWndVideo, MAKELPARAM(HTCLIENT, HIWORD(lParam)))) {
					SetCursor(LoadCursorW(nullptr, IDC_ARROW));
				}
				return TRUE;
			case WM_COMMAND:
				if (hRoot) {
					PostMessageW(hRoot, msg, wParam, lParam);
				}
				return 0;
		}
		return DefWindowProcW(hWnd, msg, wParam, lParam);
	}

	// UI thread: the windows of a Create() that was asked for from another thread
	void CreateOnUI()
	{
		auto lk = LockUI();
		if (!m_bWanted || m_hWndChild) {
			return;
		}
		if (!CreateWindows(m_hWndVideoReq)) {
			DLog(L"CWinStereoPresenter: could not create the windows");
			m_bFailed = true;
			return;
		}
		RequestApply(); // what Paint() wished for meanwhile
	}

	static void RunCreateOnUI(LPARAM lParam)
	{
		std::shared_ptr<Impl>* pp = (std::shared_ptr<Impl>*)lParam;
		(*pp)->CreateOnUI();
		delete pp;
	}

	bool CreateWindows(HWND hWndVideo)
	{
		HINSTANCE hInst = GetModuleHandleW(nullptr);

		WNDCLASSEXW wc = { sizeof(wc) };
		if (!GetClassInfoExW(hInst, g_szStereoClass, &wc)) {
			wc = { sizeof(wc) };
			wc.style         = CS_DBLCLKS | CS_NOCLOSE;
			wc.lpfnWndProc   = WndProc;
			wc.hInstance     = hInst;
			wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
			wc.lpszClassName = g_szStereoClass;
			if (!RegisterClassExW(&wc)) {
				DLog(L"CWinStereoPresenter: RegisterClassEx failed (%u)", GetLastError());
				return false;
			}
		}

		m_hWndVideo = hWndVideo;
		m_dwUIThread = GetCurrentThreadId();
		HWND hRoot = GetAncestor(hWndVideo, GA_ROOT);

		m_hWndChild = CreateWindowExW(0, g_szStereoClass, L"", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 1, 1, hWndVideo, nullptr, hInst, this);
		// owned by the player's frame window: its accelerators still work (MFC walks the owner chain), and it stays above it
		m_hWndPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, g_szStereoClass, L"MPC-3D Windows stereo", WS_POPUP,
									  0, 0, 1, 1, hRoot != hWndVideo ? hRoot : nullptr, nullptr, hInst, this);
		DLog(L"CWinStereoPresenter::Create() : video window %p, child %p, popup %p, UI thread %u", hWndVideo, m_hWndChild, m_hWndPopup, m_dwUIThread);
		return m_hWndChild && m_hWndPopup;
	}

	// ---------------------------------------------------------------- D3D11 / DXGI

	void ReleaseTextures()
	{
		m_pTex[0].Release();
		m_pTex[1].Release();
		m_hTex[0] = m_hTex[1] = nullptr;
	}

	// Leaves fullscreen first (restores the desktop display mode), then drops the swap chain and hides the windows.
	void ReleaseSwapChain()
	{
		m_llAdvance = 0;
		if (m_hWndPopup) {
			HWND hPopup = m_hWndPopup;
			g_hScreenWnd.compare_exchange_strong(hPopup, nullptr); // first: the focus goes back to the player below
		}
		if (m_pSC) {
			BOOL bFS = FALSE;
			if (SUCCEEDED(m_pSC->GetFullscreenState(&bFS, nullptr)) && bFS) {
				HRESULT hr = m_pSC->SetFullscreenState(FALSE, nullptr);
				DLog(L"CWinStereoPresenter: SetFullscreenState(FALSE) : 0x%08x", hr);
			}
			m_pSC.Release();
		}
		if (m_pCtx) {
			m_pCtx->ClearState();
			m_pCtx->Flush();
		}
		if (m_hWndPopup && IsWindowVisible(m_hWndPopup)) {
			ShowWindow(m_hWndPopup, SW_HIDE);
			HWND hRoot = GetAncestor(m_hWndVideo, GA_ROOT);
			DWORD pidFg = 0;
			GetWindowThreadProcessId(GetForegroundWindow(), &pidFg);
			if (hRoot && m_kind == KindFullscreen && (!m_bBorderless || pidFg == GetCurrentProcessId())) {
				SetForegroundWindow(hRoot); // the player takes the focus back
			}
		}
		if (m_hWndChild && IsWindowVisible(m_hWndChild)) {
			ShowWindow(m_hWndChild, SW_HIDE);
		}
		m_kind = KindNone;
		m_scW = m_scH = 0;
		m_bufW = 0;
		m_bufH = 0;
		m_bInFullscreen = false;
		KeepWindows(false); // the desktop mode is back (DisableStereo may change it once more: the main window waits for the last change)
	}

	void ReleaseDevice()
	{
		ReleaseSwapChain();
		DisableStereo(L"renderer closed");
		m_pDispCtl.Release();
		ReleaseTextures();
		m_pQuery.Release();
		m_pCtx.Release();
		m_pDev.Release();
		m_pOutput.Release();
		m_modes.clear();
		m_strDevice.clear();
		m_pAdapter.Release();
		m_pFactory.Release();
	}

	// D3D11 device on the adapter with the given LUID (the one of the renderer's D3D9Ex device: shared textures only open there).
	bool EnsureDevice(const LUID& luid)
	{
		if (m_pDev && m_luid.LowPart == luid.LowPart && m_luid.HighPart == luid.HighPart) {
			return true;
		}
		ReleaseDevice();

		if (!m_hDXGI) {
			m_hDXGI = LoadLibraryW(L"dxgi.dll");
		}
		if (!m_hD3D11) {
			m_hD3D11 = LoadLibraryW(L"d3d11.dll");
		}
		if (!m_hDXGI || !m_hD3D11) {
			DLog(L"CWinStereoPresenter: dxgi.dll / d3d11.dll not available");
			return false;
		}
		(FARPROC&)m_pfnCreateFactory = GetProcAddress(m_hDXGI, "CreateDXGIFactory1");
		(FARPROC&)m_pfnCreateDevice  = GetProcAddress(m_hD3D11, "D3D11CreateDevice");
		if (!m_pfnCreateFactory || !m_pfnCreateDevice) {
			return false;
		}

		HRESULT hr = m_pfnCreateFactory(__uuidof(IDXGIFactory2), (void**)&m_pFactory);
		if (FAILED(hr)) {
			DLog(L"CWinStereoPresenter: no IDXGIFactory2 (DXGI 1.2 needs Windows 8 or the Windows 7 platform update): 0x%08x", hr);
			return false;
		}

		CComPtr<IDXGIAdapter1> pAdapter;
		for (UINT i = 0; m_pFactory->EnumAdapters1(i, &pAdapter) != DXGI_ERROR_NOT_FOUND; i++, pAdapter.Release()) {
			DXGI_ADAPTER_DESC1 ad = {};
			pAdapter->GetDesc1(&ad);
			DLog(L"CWinStereoPresenter: adapter %u: %s LUID %08x:%08x%s", i, ad.Description, ad.AdapterLuid.HighPart, ad.AdapterLuid.LowPart,
				 (ad.AdapterLuid.LowPart == luid.LowPart && ad.AdapterLuid.HighPart == luid.HighPart) ? L" <= the D3D9Ex adapter (LUID match)" : L"");
			if (ad.AdapterLuid.LowPart == luid.LowPart && ad.AdapterLuid.HighPart == luid.HighPart) {
				m_pAdapter = pAdapter;
				m_bNvidia = (ad.VendorId == 0x10DE);
				break;
			}
		}
		if (!m_pAdapter) {
			DLog(L"CWinStereoPresenter: no DXGI adapter with the LUID %08x:%08x of the D3D9Ex device", luid.HighPart, luid.LowPart);
			return false;
		}

		const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
		D3D_FEATURE_LEVEL got = {};
		hr = m_pfnCreateDevice(m_pAdapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
							   levels, (UINT)std::size(levels), D3D11_SDK_VERSION, &m_pDev, &got, &m_pCtx);
		if (hr == E_INVALIDARG) { // no 11.1 runtime: retry without it
			hr = m_pfnCreateDevice(m_pAdapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
								   levels + 1, (UINT)std::size(levels) - 1, D3D11_SDK_VERSION, &m_pDev, &got, &m_pCtx);
		}
		DLog(L"CWinStereoPresenter: D3D11CreateDevice : 0x%08x (feature level 0x%x)", hr, got);
		if (FAILED(hr)) {
			m_pAdapter.Release();
			m_pFactory.Release();
			return false;
		}

		D3D11_QUERY_DESC qd = { D3D11_QUERY_EVENT, 0 };
		m_pDev->CreateQuery(&qd, &m_pQuery);
		m_luid = luid;
		return true;
	}

	// The output of the adapter that shows the monitor, and its stereo display modes.
	void FindOutput(const std::wstring& strDevice)
	{
		m_pOutput.Release();
		m_modes.clear();
		m_strDevice = strDevice;

		CComPtr<IDXGIOutput> pOut;
		for (UINT j = 0; m_pAdapter->EnumOutputs(j, &pOut) != DXGI_ERROR_NOT_FOUND; j++, pOut.Release()) {
			DXGI_OUTPUT_DESC od = {};
			pOut->GetDesc(&od);
			if (strDevice != od.DeviceName) {
				continue;
			}
			CComQIPtr<IDXGIOutput1> pOut1(pOut);
			if (!pOut1) {
				break;
			}
			m_pOutput = pOut1;

			UINT n = 0;
			if (SUCCEEDED(pOut1->GetDisplayModeList1(DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ENUM_MODES_STEREO, &n, nullptr)) && n) {
				std::vector<DXGI_MODE_DESC1> all(n);
				if (SUCCEEDED(pOut1->GetDisplayModeList1(DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ENUM_MODES_STEREO, &n, all.data()))) {
					for (UINT k = 0; k < n; k++) {
						if (all[k].Stereo) { // the list holds the normal modes too
							m_modes.push_back(all[k]);
						}
					}
				}
			}
			m_bFakeStereo = false;
			if (m_modes.empty() && GetEnvironmentVariableW(L"MPC3D_WS_TEST", nullptr, 0)) {
				UINT n2 = 0;
				if (SUCCEEDED(pOut1->GetDisplayModeList1(DXGI_FORMAT_B8G8R8A8_UNORM, 0, &n2, nullptr)) && n2) {
					std::vector<DXGI_MODE_DESC1> all(n2);
					if (SUCCEEDED(pOut1->GetDisplayModeList1(DXGI_FORMAT_B8G8R8A8_UNORM, 0, &n2, all.data()))) {
						for (UINT k = 0; k < n2; k++) {
							if ((all[k].Width == 1920 && all[k].Height == 1080) || (all[k].Width == 1280 && all[k].Height == 720)) {
								m_modes.push_back(all[k]);
							}
						}
					}
				}
				m_bFakeStereo = !m_modes.empty();
				DLog(L"CWinStereoPresenter: MPC3D_WS_TEST: %u plain modes used instead of stereo modes", (UINT)m_modes.size());
			}
			DLog(L"CWinStereoPresenter: output %s desktop rect %d,%d-%d,%d : %u stereo display modes", od.DeviceName, od.DesktopCoordinates.left, od.DesktopCoordinates.top, od.DesktopCoordinates.right, od.DesktopCoordinates.bottom, (UINT)m_modes.size());
			for (size_t k = 0; k < m_modes.size() && k < 12; k++) {
				DLog(L"    stereo mode %ux%u @ %.3f", m_modes[k].Width, m_modes[k].Height, ModeRate(m_modes[k]));
			}
			return;
		}
		DLog(L"CWinStereoPresenter: monitor %s is not an output of the D3D adapter", strDevice.c_str());
	}

	// 1920x1080 at 23.976 / 24 for film (the HDMI frame packing format of Blu-ray 3D); other frame rates take 1280x720 (the other
	// HDMI 1.4a frame packing format) at 50 for 25 / 50 fps, else 59.94 / 60. A mode the display lacks falls to the nearest one.
	const DXGI_MODE_DESC1* ChooseMode(double fps) const
	{
		const bool bFilm = fps <= 0.0 || fps < 24.6;
		const double tw = bFilm ? 1920.0 : 1280.0, th = bFilm ? 1080.0 : 720.0;
		double target;
		if (bFilm) {
			target = fps >= 23.99 ? 24.0 : 23.976;
		} else if ((fps > 24.6 && fps < 26.5) || (fps >= 49.0 && fps < 51.0)) {
			target = 50.0;
		} else if (fabs(fps - 29.97) < 0.02 || fabs(fps - 59.94) < 0.03) {
			target = 59.94;
		} else {
			target = 60.0;
		}

		const DXGI_MODE_DESC1* pBest = nullptr;
		double bestScore = 1e30;
		for (const auto& m : m_modes) {
			double score = fabs((double)m.Width * m.Height - tw * th) / 1000.0 + fabs(ModeRate(m) - target);
			if (m.ScanlineOrdering == DXGI_MODE_SCANLINE_ORDER_UPPER_FIELD_FIRST || m.ScanlineOrdering == DXGI_MODE_SCANLINE_ORDER_LOWER_FIELD_FIRST) {
				score += 5000.0; // interlaced
			}
			if (score < bestScore) {
				bestScore = score;
				pBest = &m;
			}
		}
		return pBest;
	}

	HRESULT CreateSC(HWND hWnd, UINT w, UINT h, bool bStereo, const DXGI_MODE_DESC1* pFSMode)
	{
		DXGI_SWAP_CHAIN_DESC1 d = {};
		d.Width       = w;
		d.Height      = h;
		d.Format      = DXGI_FORMAT_B8G8R8A8_UNORM;
		d.Stereo      = bStereo;
		d.SampleDesc  = { 1, 0 };
		d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		// Fullscreen: the picture on the TV and three more, as the NVIDIA mode has. With one more only, the copy of every frame waited for the
		// TV to let go of it (about 40 of the 42 ms a frame has), and any small delay made the renderer late: it dropped frames.
		const bool bFullscreen = pFSMode || hWnd == m_hWndPopup;
		d.BufferCount = bFullscreen ? 4 : 2;
		if (bFullscreen) {
			WCHAR szTest[4] = {}; // diagnostics only: another number of buffers, to compare
			if (GetEnvironmentVariableW(L"MPC3D_WS_BUFFERS", szTest, 4) && szTest[0] >= L'2' && szTest[0] <= L'8') {
				d.BufferCount = szTest[0] - L'0';
			}
			// at most two frames wait for the TV, so the picture is not shown much later than its sound (the default is three)
			CComQIPtr<IDXGIDevice1> pDXGIDev(m_pDev);
			const HRESULT hrLat = pDXGIDev ? pDXGIDev->SetMaximumFrameLatency(2) : E_NOINTERFACE;
			DLog(L"CWinStereoPresenter: %u buffers, two frames may wait: 0x%08x", d.BufferCount, hrLat);
		}
		d.Scaling     = DXGI_SCALING_STRETCH;
		d.SwapEffect  = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
		d.AlphaMode   = DXGI_ALPHA_MODE_IGNORE;
		d.Flags       = pFSMode ? DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH : 0;

		DXGI_SWAP_CHAIN_FULLSCREEN_DESC fd = {};
		if (pFSMode) {
			fd.RefreshRate = pFSMode->RefreshRate;
			fd.ScanlineOrdering = pFSMode->ScanlineOrdering;
			fd.Scaling = pFSMode->Scaling;
			fd.Windowed = TRUE; // goes fullscreen with SetFullscreenState below
		}

		m_pSC.Release();
		HRESULT hr = m_pFactory->CreateSwapChainForHwnd(m_pDev, hWnd, &d, pFSMode ? &fd : nullptr, nullptr, &m_pSC);
		DLog(L"CWinStereoPresenter: CreateSwapChainForHwnd %ux%u stereo=%d fullscreen-capable=%d : 0x%08x", w, h, bStereo, !!pFSMode, hr);
		if (SUCCEEDED(hr)) {
			m_pFactory->MakeWindowAssociation(hWnd, DXGI_MWA_NO_ALT_ENTER); // Alt+Enter is the player's
			m_scW = w;
			m_scH = h;
			m_scStereo = bStereo;
		}
		return hr;
	}

	bool BuildFullscreen(const DXGI_MODE_DESC1& mode)
	{
		DXGI_OUTPUT_DESC od = {};
		m_pOutput->GetDesc(&od);
		const RECT rc = od.DesktopCoordinates;

		// a window keeps its DXGI swap chain association: every fullscreen entry gets a new popup (creating a second flip swap chain on the
		// same window failed with DXGI_ERROR_INVALID_CALL on the second entry)
		if (m_bPopupUsed) {
			HWND hOld = m_hWndPopup;
			HWND hRoot = GetAncestor(m_hWndVideo, GA_ROOT);
			m_hWndPopup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, g_szStereoClass, L"MPC-3D Windows stereo", WS_POPUP,
										  0, 0, 1, 1, hRoot != m_hWndVideo ? hRoot : nullptr, nullptr, GetModuleHandleW(nullptr), this);
			DLog(L"CWinStereoPresenter: new popup %p (old %p)", m_hWndPopup, hOld);
			DestroyWindow(hOld);
			if (!m_hWndPopup) {
				return false;
			}
		}
		m_bPopupUsed = true;

		KeepWindows(true); // the display mode changes below

		if (m_bBorderless) {
			if ((m_pFactory->IsWindowedStereoEnabled() || m_bFakeStereo) && BuildBorderless(mode)) {
				return true;
			}
			DLog(L"CWinStereoPresenter: no borderless 3D here, exclusive fullscreen instead");
			m_bBorderless = false;
			RestoreMode();
		}

		// the popup covers the monitor and takes the focus: exclusive fullscreen ends when its window is deactivated
		ShowWindow(m_hWndChild, SW_HIDE);
		SetWindowPos(m_hWndPopup, HWND_TOPMOST, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, SWP_SHOWWINDOW);
		SetForegroundWindow(m_hWndPopup);
		SetFocus(m_hWndPopup);

		HRESULT hr = CreateSC(m_hWndPopup, mode.Width, mode.Height, !m_bFakeStereo, &mode);
		if (FAILED(hr)) {
			return false;
		}

		hr = m_pSC->SetFullscreenState(TRUE, m_pOutput);
		// refused while another program is active or the display is still busy with the mode change
		for (int i = 0; i < 8 && hr == DXGI_ERROR_NOT_CURRENTLY_AVAILABLE; i++) {
			const HWND hFg = GetForegroundWindow();
			DWORD pidFg = 0;
			WCHAR cls[64] = {};
			if (hFg) {
				GetWindowThreadProcessId(hFg, &pidFg);
				GetClassNameW(hFg, cls, 64);
			}
			const BOOL bFg = SetForegroundWindow(m_hWndPopup);
			DLog(L"CWinStereoPresenter: SetFullscreenState(TRUE) : not available now, active was '%s' of process %u (ours %u, the 3D window %d), made active %d", cls, pidFg, GetCurrentProcessId(), hFg == m_hWndPopup, bFg);
			Sleep(250);
			hr = m_pSC->SetFullscreenState(TRUE, m_pOutput);
		}
		DLog(L"CWinStereoPresenter: SetFullscreenState(TRUE) on %ux%u @ %.3f : 0x%08x", mode.Width, mode.Height, ModeRate(mode), hr);
		if (FAILED(hr)) {
			return false;
		}

		// the standard sequence: after SetFullscreenState the target mode is stated once more with the wanted size and rate
		DXGI_MODE_DESC md = {};
		md.Width            = mode.Width;
		md.Height           = mode.Height;
		md.RefreshRate      = mode.RefreshRate;
		md.Format           = mode.Format;
		md.ScanlineOrdering = mode.ScanlineOrdering;
		md.Scaling          = mode.Scaling;
		hr = m_pSC->ResizeTarget(&md);
		DLog(L"CWinStereoPresenter: ResizeTarget : 0x%08x", hr);
		hr = m_pSC->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH); // the window changed its size: the buffers follow it
		DLog(L"CWinStereoPresenter: ResizeBuffers after ResizeTarget : 0x%08x", hr);

		BOOL bFS = FALSE;
		CComPtr<IDXGIOutput> pOutNow;
		m_pSC->GetFullscreenState(&bFS, &pOutNow);
		DXGI_SWAP_CHAIN_DESC1 d = {};
		m_pSC->GetDesc1(&d);
		DLog(L"CWinStereoPresenter: fullscreen state %d, buffers %ux%u stereo=%d, windowed stereo enabled %d", bFS, d.Width, d.Height, d.Stereo, m_pFactory->IsWindowedStereoEnabled());
		if (!bFS) {
			return false;
		}

		m_mode = mode;
		m_kind = KindFullscreen;
		m_bufW = (LONG)mode.Width;
		m_bufH = (LONG)mode.Height;
		m_bInFullscreen = true;
		g_hScreenWnd = m_hWndPopup;
		return true;
	}

	void BuildWindowed(bool bStereo, const RECT& rc)
	{
		const UINT w = (UINT)std::max<LONG>(1, rc.right - rc.left);
		const UINT h = (UINT)std::max<LONG>(1, rc.bottom - rc.top);

		ShowWindow(m_hWndPopup, SW_HIDE);
		SetWindowPos(m_hWndChild, HWND_TOP, rc.left, rc.top, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);

		HRESULT hr = E_FAIL;
		if (bStereo) {
			hr = CreateSC(m_hWndChild, w, h, true, nullptr);
		}
		if (FAILED(hr)) {
			bStereo = false;
			hr = CreateSC(m_hWndChild, w, h, false, nullptr);
		}
		if (SUCCEEDED(hr)) {
			m_kind = bStereo ? KindWindowedStereo : KindMono;
			m_bufW = (LONG)w;
			m_bufH = (LONG)h;
		} else {
			DLog(L"CWinStereoPresenter: no windowed swap chain either: 0x%08x", hr);
			m_bFailed = true;
		}
	}

	// Tells the main window that the display mode is about to change (bEnter) or is back, so it can note where the other applications'
	// windows are and put them back (Windows moves them off the shrunk desktop and does not move them back). Same thread: a direct
	// call, so a leave and a following enter stay in order; another thread posts.
	void KeepWindows(bool bEnter)
	{
		if (bEnter == m_bKeepNotified) {
			return;
		}
		m_bKeepNotified = bEnter;
		CWnd* pMain = AfxGetApp() ? AfxGetApp()->m_pMainWnd : nullptr;
		if (pMain && pMain->GetSafeHwnd() && IsWindow(pMain->m_hWnd)) {
			if (GetCurrentThreadId() == m_dwUIThread) {
				pMain->SendMessage(WM_WINSTEREO_FS, bEnter ? 1 : 0, 0);
			} else {
				pMain->PostMessage(WM_WINSTEREO_FS, bEnter ? 1 : 0, 0);
			}
		}
	}

	void Notify(UINT kind, double rate = 0.0, UINT w = 0, UINT h = 0)
	{
		CWnd* pMain = AfxGetApp() ? AfxGetApp()->m_pMainWnd : nullptr;
		if (pMain) {
			pMain->PostMessage(WM_INFO_WINSTEREO, (WPARAM)(kind | ((UINT)(rate * 1000.0 + 0.5) << 8)), MAKELPARAM(w, h));
		}
	}

	// UI thread: makes the windows and the swap chain match what the renderer asked for
	void Apply()
	{
		auto lk = LockUI();

		m_bPending = false; // before reading the wish: a change after this re-posts
		Params p;
		{
			std::lock_guard<std::mutex> lw(m_wantLock);
			p = m_want;
		}
		if (!p.hWndVideo || m_bFailed || !m_hWndChild || !m_hWndPopup) {
			return;
		}
		// a loss counts only for the fullscreen it happened in: leaving fullscreen, or entering it anew, ends it
		const unsigned nEntries = g_nPlayerFullscreenEntries;
		if (!p.bPlayerFullscreen || nEntries != m_nFullscreenEntries) {
			m_bFSSuppressed = false;
		}
		m_nFullscreenEntries = nEntries;
		if (m_bFSSuppressed && p.bPlayerFullscreen) {
			// The 3D fullscreen was lost and the player has not left its own fullscreen since. The desktop mode comes back meanwhile, so
			// the frame window does not cover the monitor for a moment: that is no new fullscreen. (Taking it for one made an endless
			// loop of mode changes: no signal on the TV, the other monitor blinking.)
			p.bFullscreen = m_bPrevFullscreen;
		}
		if (m_bDeviceLost) {
			DLog(L"CWinStereoPresenter: Apply: the device was lost, making it again");
			ReleaseDevice(); // EnsureDevice() below makes a new one; the eye textures are opened again with the next frame
			m_bDeviceLost = false;
		}

		if (!EnsureDevice(p.luid)) {
			m_bFailed = true;
			ReleaseSwapChain();
			return;
		}

		MONITORINFOEXW mi = { sizeof(mi) };
		GetMonitorInfoW(MonitorFromWindow(p.hWndVideo, MONITOR_DEFAULTTONEAREST), &mi);
		const std::wstring strDevice = mi.szDevice;
		if (strDevice != m_strDevice) {
			// another monitor: nothing of the old one stays (leave its fullscreen first)
			ReleaseSwapChain();
			FindOutput(strDevice);
			m_bPrevFullscreen = m_bFSSuppressed && p.bPlayerFullscreen && p.bFullscreen; // a player that is fullscreen already (a file opened in fullscreen) enters the 3D mode below
		}
		if (p.bFullscreen && !m_bPrevFullscreen) {
			// entering fullscreen: list the stereo modes again. They exist only while Windows' "3D display mode" is on,
			// which the user may have switched on (or off) after the player started.
			ReleaseSwapChain();
			m_bBorderless = !g_bExclusive && GetEnvironmentVariableW(L"MPC3D_WS_EXCLUSIVE", nullptr, 0) == 0;
			if (m_bNvidia) {
				DLog(L"CWinStereoPresenter: NVIDIA card, no Windows stereo: Windows' 3D display mode is not touched");
			} else {
				KeepWindows(true); // before Windows' 3D display mode is switched on and the display mode changes
				EnableStereo(); // on only while this player is in stereo fullscreen
			}
			FindOutput(strDevice);
			m_bPrevFullscreen = true;
			m_bFSSuppressed = false;
			m_bStereoWait = m_bWeEnabled && m_modes.empty();
			m_stereoWaitStart = GetTickCount64();
			m_nWaitPolls = 0;
		} else if (m_bStereoWait) {
			FindOutput(strDevice);
		}

		if (m_bStereoWait) {
			if (!p.bFullscreen || !m_modes.empty()) {
				DLog(L"CWinStereoPresenter: stereo wait over after %u ms: %u stereo modes", (UINT)(GetTickCount64() - m_stereoWaitStart), (UINT)m_modes.size());
				m_bStereoWait = false;
			} else if (GetTickCount64() - m_stereoWaitStart > 5000) {
				DLog(L"CWinStereoPresenter: no stereo display modes appeared within 5 s after switching Windows' 3D display mode on");
				m_bStereoWait = false;
			} else {
				if (m_nWaitPolls++ % 8 == 4) { // the DXGI objects may keep the old state: look again with a new factory
					DLog(L"CWinStereoPresenter: waiting for stereo modes (poll %u), IsStereoEnabled=%d", m_nWaitPolls, m_pDispCtl ? m_pDispCtl->IsStereoEnabled() : -1);
				}
				SetTimer(m_hWndChild, 1, 250, nullptr); // look again without blocking the message pump
				return;
			}
		}

		if (!p.bFullscreen && (m_bWeEnabled || !m_strModeSet.empty())) { // (Windows' 3D display mode can be the user's own: the desktop mode is ours)
			// fullscreen is over: leave the DXGI fullscreen first, then switch the 3D display mode off
			ReleaseSwapChain();
			DisableStereo(L"fullscreen left");
			FindOutput(strDevice);
		}

		const bool bModes = !m_modes.empty();
		const bool bWinStereo = m_pFactory->IsWindowedStereoEnabled() != FALSE && GetTickCount64() >= m_stereoOffUntil; // the setting needs a moment to show
		if (!p.bFullscreen) {
			// In a window the lack of modes means nothing: Windows' 3D display mode is switched on only for fullscreen, and there are
			// none before. Every fullscreen is a new try, with its own message.
			m_strDeviceNoticed.clear();
		} else if (!bModes && !bWinStereo) {
			if (!m_bFSSuppressed && !m_bFSLost && m_strDeviceNoticed != strDevice) { // a 3D fullscreen that was lost: there was one
				m_strDeviceNoticed = strDevice;
				DLog(L"CWinStereoPresenter: no Windows stereo on this display: the left eye is shown in 2D");
				Notify(0);
			}
		} else {
			m_strDeviceNoticed.clear();
		}

		if (p.bFullscreen != m_bPrevFullscreen) {
			m_bPrevFullscreen = p.bFullscreen;
			m_bFSSuppressed = false; // a new try with every change of the player's fullscreen
		}
		if (m_bFSLost.exchange(false)) {
			DLog(L"CWinStereoPresenter: fullscreen was lost, back to the window until the player's fullscreen changes");
			m_bFSSuppressed = p.bPlayerFullscreen; // (leaving fullscreen ends it too: that must not block the next one)
			Notify(2); // the player recovers it if this was a dropped link (it leaves and enters fullscreen again)
		}

		Kind want = bWinStereo ? KindWindowedStereo : KindMono;
		const DXGI_MODE_DESC1* pMode = nullptr;
		if (p.bFullscreen && bModes && !m_bFSSuppressed) {
			pMode = ChooseMode(p.fps);
			if (pMode) {
				want = KindFullscreen;
			}
		}

		DLog(L"CWinStereoPresenter: Apply: monitor %s, fullscreen wanted %d, stereo modes %u, windowed stereo %d, fullscreen suppressed %d -> %s", m_strDevice.c_str(), p.bFullscreen, (UINT)m_modes.size(), bWinStereo, m_bFSSuppressed,
			 want == KindFullscreen ? L"stereo fullscreen" : want == KindWindowedStereo ? L"windowed stereo" : L"2D (left eye)");

		if (want == KindFullscreen) {
			if (m_kind != KindFullscreen || !SameMode(*pMode, m_mode)) {
				const DXGI_MODE_DESC1 mode = *pMode;
				DLog(L"CWinStereoPresenter: fullscreen stereo mode %ux%u @ %.3f for %.3f fps", mode.Width, mode.Height, ModeRate(mode), p.fps);
				ReleaseSwapChain();
				if (BuildFullscreen(mode)) {
					Notify(m_bBorderless ? 1 : 1 | 0x80, ModeRate(mode), mode.Width, mode.Height); // 0x80: exclusive
					Notify(3, 0.0, mode.Width, mode.Height); // empty until the next frame: a paused video is drawn again
				} else {
					DLog(L"CWinStereoPresenter: could not go to the stereo display mode, staying in the window");
					ReleaseSwapChain();
					m_bFSSuppressed = true;
					Notify(4);
					want = bWinStereo ? KindWindowedStereo : KindMono;
				}
			}
		}

		if (want != KindFullscreen && p.bFullscreen && (m_bWeEnabled || !m_strModeSet.empty())) {
			const bool bOurs = m_bWeEnabled;
			ReleaseSwapChain();
			DisableStereo(L"no stereo fullscreen");
			if (bOurs) {
				want = KindMono;
			}
		}

		if (want != KindFullscreen) {
			const UINT w = (UINT)std::max<LONG>(1, p.rcWindow.right - p.rcWindow.left);
			const UINT h = (UINT)std::max<LONG>(1, p.rcWindow.bottom - p.rcWindow.top);
			if (m_kind != want || !m_pSC) {
				ReleaseSwapChain();
				BuildWindowed(want == KindWindowedStereo, p.rcWindow);
				if (m_pSC) {
					Notify(3, 0.0, w, h); // empty until the next frame
				}
			} else {
				SetWindowPos(m_hWndChild, HWND_TOP, p.rcWindow.left, p.rcWindow.top, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
				if (w != m_scW || h != m_scH) {
					HRESULT hr = m_pSC->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0);
					DLog(L"CWinStereoPresenter: ResizeBuffers %ux%u : 0x%08x", w, h, hr);
					if (SUCCEEDED(hr)) {
						m_scW = w;
						m_scH = h;
						m_bufW = (LONG)w;
						m_bufH = (LONG)h;
						Notify(3, 0.0, w, h); // empty until the next frame
					} else {
						ReleaseSwapChain(); // rebuilt with the next request
						PostMessageW(m_hWndChild, WM_WS_APPLY, 0, 0);
					}
				}
			}
		}
	}

	// UI thread (or the destroying thread after the UI thread is gone)
	void DestroyAll()
	{
		auto lk = LockUI();
		ReleaseDevice();
		if (m_hWndPopup) {
			HWND h = m_hWndPopup;
			m_hWndPopup = nullptr;
			DestroyWindow(h);
		}
		if (m_hWndChild) {
			HWND h = m_hWndChild;
			m_hWndChild = nullptr;
			DestroyWindow(h);
		}
		if (m_hD3D11) {
			FreeLibrary(m_hD3D11);
			m_hD3D11 = nullptr;
		}
		if (m_hDXGI) {
			FreeLibrary(m_hDXGI);
			m_hDXGI = nullptr;
		}
		m_bPrevFullscreen = false;
		m_bFSSuppressed = false;
		m_strDeviceNoticed.clear();
		m_bOpenFailedLogged = false;
	}

	// ---------------------------------------------------------------- per frame

	bool OpenTextures(HANDLE hLeft, HANDLE hRight)
	{
		if (m_pTex[0] && m_pTex[1] && m_hTex[0] == hLeft && m_hTex[1] == hRight) {
			return true;
		}
		ReleaseTextures();
		HANDLE h[2] = { hLeft, hRight };
		for (int i = 0; i < 2; i++) {
			HRESULT hr = h[i] ? m_pDev->OpenSharedResource(h[i], __uuidof(ID3D11Texture2D), (void**)&m_pTex[i]) : E_HANDLE;
			if (FAILED(hr)) {
				if (!m_bOpenFailedLogged) {
					m_bOpenFailedLogged = true;
					DLog(L"CWinStereoPresenter: OpenSharedResource(eye %d) : 0x%08x", i, hr);
				}
				ReleaseTextures();
				return false;
			}
			m_hTex[i] = h[i];
		}
		m_bOpenFailedLogged = false;
		return true;
	}

	// ---- per second diagnostics (renderer thread)
	std::atomic<bool> m_bPresentFailLogged { false };
	std::atomic<bool> m_bTexturesStale { false }; // the renderer recreated the shared textures (device reset): reopen even if a handle value repeats
	ULONGLONG m_diagLast = 0;
	UINT m_cOk = 0, m_cLockMiss = 0, m_cNotReady = 0, m_cOpenFail = 0, m_cMismatch = 0, m_cErr = 0;
	HRESULT m_hrLast = S_OK;

	static BOOL CALLBACK EnumZ(HWND h, LPARAM l)
	{
		struct Z { int idx; HWND popup, root; int popupIdx, rootIdx; int shown; RECT mon; Impl* p; };
		Z* z = (Z*)l;
		z->idx++;
		if (h == z->popup) { z->popupIdx = z->idx; }
		if (h == z->root) { z->rootIdx = z->idx; }
		RECT r;
		if (z->shown < 4 && IsWindowVisible(h) && GetWindowRect(h, &r)) {
			RECT x;
			if (IntersectRect(&x, &r, &z->mon)) {
				WCHAR cls[64] = {}, txt[48] = {};
				GetClassNameW(h, cls, 64);
				// not GetWindowText: for the player's own windows it sends WM_GETTEXT to the UI thread, which can be waiting for the render
				// lock this thread holds (both then hang)
				InternalGetWindowText(h, txt, 48);
				DLog(L"    z-order #%d: %p '%s' '%s' rect %d,%d-%d,%d topmost=%d%s", z->idx, h, cls, txt, r.left, r.top, r.right, r.bottom,
					 !!(GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOPMOST), h == z->popup ? L" <= stereo popup" : h == z->root ? L" <= player frame" : L"");
				z->shown++;
			}
		}
		return TRUE;
	}

	// once a second: what the presenter did, and what is on screen over the monitor (the caller holds no lock; swap chain data only when free)
	void Diag(HANDLE hLeft, HANDLE hRight)
	{
		const ULONGLONG now = GetTickCount64();
		if (now - m_diagLast < 1000) {
			return;
		}
		m_diagLast = now;
		DLog(L"CWinStereoPresenter diag: presented %u, lock misses %u, not ready %u, open failed %u, size mismatch %u, errors %u, last Present 0x%08x; renderer handles %p %p",
			 m_cOk, m_cLockMiss, m_cNotReady, m_cOpenFail, m_cMismatch, m_cErr, m_hrLast, hLeft, hRight);
		m_cOk = m_cLockMiss = m_cNotReady = m_cOpenFail = m_cMismatch = m_cErr = 0;
		std::unique_lock<std::mutex> lk(m_lock, std::try_to_lock);
		if (!lk.owns_lock()) {
			DLog(L"    (UI side busy)");
			return;
		}
		BOOL bFS = FALSE;
		if (m_pSC) {
			m_pSC->GetFullscreenState(&bFS, nullptr);
		}
		HWND hRoot = GetAncestor(m_hWndVideo, GA_ROOT);
		RECT rp = {}, rr = {};
		GetWindowRect(m_hWndPopup, &rp);
		GetWindowRect(hRoot, &rr);
		DLog(L"    kind %d, swap chain %p %ux%u stereo=%d fullscreen state %d; D3D11 textures %p %p; popup visible=%d rect %d,%d-%d,%d; frame visible=%d rect %d,%d-%d,%d style 0x%llx",
			 (int)m_kind, (void*)m_pSC.p, m_scW, m_scH, m_scStereo, bFS, m_hTex[0], m_hTex[1],
			 IsWindowVisible(m_hWndPopup), rp.left, rp.top, rp.right, rp.bottom, IsWindowVisible(hRoot), rr.left, rr.top, rr.right, rr.bottom, (unsigned long long)GetWindowLongPtrW(hRoot, GWL_STYLE));
		if (m_kind == KindFullscreen && m_pOutput) {
			DXGI_OUTPUT_DESC od = {};
			m_pOutput->GetDesc(&od);
			struct Z { int idx; HWND popup, root; int popupIdx, rootIdx; int shown; RECT mon; Impl* p; } z = { 0, m_hWndPopup, hRoot, 0, 0, 0, od.DesktopCoordinates, this };
			EnumWindows(EnumZ, (LPARAM)&z);
			DLog(L"    output desktop rect %d,%d-%d,%d; z-order index popup %d, frame %d (smaller is higher)", od.DesktopCoordinates.left, od.DesktopCoordinates.top, od.DesktopCoordinates.right, od.DesktopCoordinates.bottom, z.popupIdx, z.rootIdx);
		}
	}

	HRESULT Present(HANDLE hLeft, HANDLE hRight, bool bVSync)
	{
		int why = 0; // 1 not ready, 2 open failed, 3 size mismatch, 4 error, 5 lock miss
		HRESULT hr = PresentInner(hLeft, hRight, bVSync, why);
		switch (why) {
			case 0: m_cOk++; break;
			case 1: m_cNotReady++; break;
			case 2: m_cOpenFail++; break;
			case 3: m_cMismatch++; break;
			case 4: m_cErr++; DLog(L"CWinStereoPresenter: copy / present failed 0x%08x", hr); break;
			case 5: m_cLockMiss++; break;
		}
		if (why == 0 || why == 4) {
			m_hrLast = hr;
		}
		Diag(hLeft, hRight);
		return hr;
	}

	HRESULT PresentInner(HANDLE hLeft, HANDLE hRight, bool bVSync, int& why)
	{
		std::unique_lock<std::mutex> lk(m_lock, std::try_to_lock);
		if (!lk.owns_lock()) {
			why = 5;
			return S_FALSE;
		}
		if (!m_pSC || !m_pDev || m_bFailed || m_bDeviceLost) {
			why = 1;
			return S_FALSE;
		}
		if (m_bTexturesStale.exchange(false)) {
			ReleaseTextures();
		}
		if (!OpenTextures(hLeft, hRight)) {
			why = 2;
			return S_FALSE;
		}

		CComPtr<ID3D11Texture2D> pBack;
		HRESULT hr = m_pSC->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&pBack);
		if (FAILED(hr)) {
			why = 4;
			return hr;
		}
		D3D11_TEXTURE2D_DESC bd = {}, ed = {};
		pBack->GetDesc(&bd);
		m_pTex[0]->GetDesc(&ed);
		if (ed.Width != bd.Width || ed.Height != bd.Height) {
			why = 3;
			return S_FALSE; // the eye images follow the swap chain size a frame later
		}

		D3D11_BOX box = { 0, 0, 0, ed.Width, ed.Height, 1 };
		m_pCtx->CopySubresourceRegion(pBack, D3D11CalcSubresource(0, 0, 1), 0, 0, 0, m_pTex[0], 0, &box);
		if (m_scStereo && bd.ArraySize >= 2) {
			m_pCtx->CopySubresourceRegion(pBack, D3D11CalcSubresource(0, 1, 1), 0, 0, 0, m_pTex[1], 0, &box);
		}

		// the D3D9 side writes the next frame into the same textures: wait until the copies are done
		if (m_pQuery) {
			m_pCtx->End(m_pQuery);
			m_pCtx->Flush();
			const ULONGLONG t0 = GetTickCount64();
			const LONGLONG llCopy = GetPerfCounter();
			BOOL bDone = FALSE;
			while (m_pCtx->GetData(m_pQuery, &bDone, sizeof(bDone), 0) == S_FALSE && GetTickCount64() - t0 < 50) {
				Sleep(0);
			}
			Perf(PerfCopy, (GetPerfCounter() - llCopy) / 10000.0);
		}

		pBack.Release(); // flip model: no reference to the back buffer may be held across Present
		// Borderless 3D: presented right here, as the NVIDIA mode does. When the TV is behind, the renderer has to wait, sees that it is late
		// and can skip a frame; behind a worker thread it never noticed. (Environment variable MPC3D_WS_WORKER: the worker, to compare.)
		static const bool s_bWorker = GetEnvironmentVariableW(L"MPC3D_WS_WORKER", nullptr, 0) != 0;
		if (m_kind == KindFullscreen && (!m_bBorderless || s_bWorker)) {
			// Exclusive fullscreen: DXGI waits for the window's thread (the UI thread) inside Present, and the UI thread can be waiting for the renderer
			// thread (display change, leaving fullscreen) that called us: the renderer thread must never be inside Present. The copy is done
			// and synchronized, so a worker thread presents it.
			lk.unlock();
			StartWorker();
			{
				std::lock_guard<std::mutex> lw(m_workMutex);
				if (m_bWorkReq) {
					Perf(PerfMerged, 1); // the last frame was not shown yet: this one takes its place
				}
				m_bWorkReq = true;
			}
			m_workCv.notify_one();
			return S_OK;
		}
		hr = DoPresent(bVSync);
		if (FAILED(hr)) {
			why = 4;
		}
		return SUCCEEDED(hr) ? S_OK : hr;
	}

	// ---- fullscreen presenting worker
	std::thread             m_worker;
	std::mutex              m_workMutex;
	std::condition_variable m_workCv;
	bool                    m_bWorkReq = false;
	bool                    m_bWorkStop = false;

	void StartWorker()
	{
		if (!m_worker.joinable()) {
			m_worker = std::thread([this]() { WorkerMain(); });
		}
	}

	void StopWorker()
	{
		if (m_worker.joinable()) {
			{
				std::lock_guard<std::mutex> lw(m_workMutex);
				m_bWorkStop = true;
			}
			m_workCv.notify_one();
			m_worker.join();
		}
	}

	void WorkerMain()
	{
		for (;;) {
			{
				std::unique_lock<std::mutex> lw(m_workMutex);
				m_workCv.wait(lw, [this]() { return m_bWorkReq || m_bWorkStop; });
				if (m_bWorkStop) {
					return;
				}
				m_bWorkReq = false;
			}
			// the UI thread may be waiting for m_lock while DXGI waits for the UI thread: LockUI() answers DXGI's messages, this thread just waits
			std::unique_lock<std::mutex> lk(m_lock);
			if (m_pSC && m_pDev && !m_bFailed && !m_bDeviceLost && m_kind == KindFullscreen) {
				HRESULT hr = DoPresent(true);
				if (FAILED(hr)) {
					m_cErr++;
					m_hrLast = hr;
				}
			}
		}
	}

	// ---- lip sync of the borderless 3D
	// A frame reaches the screen about 100 ms after Present(): two frames wait for the TV and Windows composes the desktop. The renderer
	// therefore draws every frame GetAdvance() early. DXGI reports when a frame was really shown; if the picture stays more than about 2/3 of
	// a frame late or early against the clock (after a hiccup), one frame is left out or shown twice.
	struct ShownFrame { UINT id; LONGLONG sent, due; }; // 100 ns, the clock of GetPerfCounter()
	ShownFrame            m_shown[32] = {};
	UINT                  m_uShownLast = 0;
	HRESULT               m_hrShown = S_FALSE;
	std::atomic<LONGLONG> m_llAdvance { 0 };
	std::atomic<LONGLONG> m_llDue { 0 };      // when the frame being painted should be on the screen, 0: no matter (paused)
	LONGLONG              m_llLastDue = 0;
	double                m_dError = 0;       // smoothed, ms, positive: the picture is late
	int                   m_nError = 0;
	ULONGLONG             m_tSyncHold = 0;    // no correction before this tick
	double                m_dFrameMs = 0;     // how long a frame lasts, 0: unknown (a 30 fps frame: two refreshes of a 60 Hz screen)
	int                   m_nCorrections = 0; // in a row
	ULONGLONG             m_tCorrection = 0;

	double FrameMs() const
	{
		const double rate = ModeRate(m_mode);
		return rate > 0 ? 1000.0 / rate : 1000.0 / 24;
	}

	void HoldSync(ULONGLONG ms)
	{
		m_dError = 0;
		m_nError = 0;
		m_tSyncHold = GetTickCount64() + ms;
	}

	// before a Present(): 1 normal, 0 leave this frame out, 2 or 4 (refreshes) show it twice as long
	int SyncStep(LONGLONG llDue)
	{
		if (!llDue || !m_llAdvance) {
			m_llLastDue = 0;
			return 1;
		}
		const double T = FrameMs();
		const double step = (llDue - m_llLastDue) / 10000.0;
		m_llLastDue = llDue;
		if (step < -T || step > 3 * T) { // the start, a seek
			HoldSync(1500);
			m_nCorrections = 0;
			m_dFrameMs = 0;
			return 1;
		}
		m_dFrameMs = m_dFrameMs > 0 ? m_dFrameMs * 0.9 + step * 0.1 : step;
		if (m_bBorderless) {
			return 1; // no queue in which frames could get late
		}
		const int nRefreshes = std::clamp((int)std::lround(m_dFrameMs / T), 1, 2); // of a frame
		const ULONGLONG now = GetTickCount64();
		if (now < m_tSyncHold || m_nError < 6 || fabs(m_dError) < std::max(0.67 * T * nRefreshes, 28.0)) { // a correction moves the picture by a whole frame; nobody sees less than 28 ms
			return 1;
		}
		if (now - m_tCorrection > 30000) {
			m_nCorrections = 0;
		}
		if (m_nCorrections >= 4) {
			return 1; // it does not help here (another frame rate than the screen's): leave it until the next seek or half a minute
		}
		m_nCorrections++;
		m_tCorrection = now;
		const int ret = m_dError > 0 ? 0 : 2 * nRefreshes;
		DLog(L"CWinStereoPresenter: lip sync: the picture is %.0f ms %s, one frame is %s", fabs(m_dError), ret ? L"early" : L"late", ret ? L"shown twice" : L"left out");
		HoldSync(1000);
		return ret;
	}

	// after a Present(); m_lock is held
	void MeasureShown(HRESULT hrPresent, LONGLONG llDue)
	{
		if (hrPresent != S_OK || m_kind != KindFullscreen) {
			return;
		}
		UINT id = 0;
		if (SUCCEEDED(m_pSC->GetLastPresentCount(&id))) {
			m_shown[id % std::size(m_shown)] = { id, GetPerfCounter(), llDue };
		}
		DXGI_FRAME_STATISTICS fs = {};
		const HRESULT hr = m_pSC->GetFrameStatistics(&fs);
		if (hr != m_hrShown) {
			m_hrShown = hr;
			DLog(L"CWinStereoPresenter: frame statistics 0x%08x", hr);
		}
		if (FAILED(hr) || !fs.PresentCount || fs.PresentCount == m_uShownLast) {
			return;
		}
		m_uShownLast = fs.PresentCount;
		const ShownFrame& f = m_shown[fs.PresentCount % std::size(m_shown)];
		if (f.id != fs.PresentCount) {
			return;
		}
		LARGE_INTEGER freq;
		QueryPerformanceFrequency(&freq);
		const LONGLONG q = fs.SyncQPCTime.QuadPart;
		LONGLONG llShown = q / freq.QuadPart * 10000000 + q % freq.QuadPart * 10000000 / freq.QuadPart;
		// the report is about the latest refresh; the frame itself came on at PresentRefreshCount
		const UINT later = fs.SyncRefreshCount - fs.PresentRefreshCount;
		if (later < 10) {
			llShown -= (LONGLONG)(later * FrameMs() * 10000);
		}
		CWinStereoPresenter::Perf(CWinStereoPresenter::PerfShown, (llShown - f.sent) / 10000.0);
		if (f.due) {
			const double err = (llShown - f.due) / 10000.0;
			CWinStereoPresenter::Perf(CWinStereoPresenter::PerfError, err);
			if (GetTickCount64() >= m_tSyncHold) {
				m_dError = m_nError ? m_dError * 0.8 + err * 0.2 : err;
				m_nError++;
			}
		}
	}

	// the swap chain's Present and what follows from its result; m_lock is held
	HRESULT DoPresent(bool bVSync)
	{
		const LONGLONG llPresent = GetPerfCounter();
		const LONGLONG llDue = m_llDue.exchange(0);
		const int step = SyncStep(llDue);
		if (!step) {
			return S_OK;
		}
		// Borderless 3D: like the NVIDIA mode, each frame is sent at its time by the render thread and does not wait for a refresh in a queue
		HRESULT hr = m_pSC->Present(m_kind == KindFullscreen ? (m_bBorderless ? 0 : step) : bVSync ? 1 : 0, 0);
		Perf(PerfPresent, (GetPerfCounter() - llPresent) / 10000.0);
		MeasureShown(hr, llDue);
		int why = 0;
		if (FAILED(hr)) {
			why = 4;
			if (!m_bPresentFailLogged.exchange(true)) {
				BOOL bFS2 = FALSE;
				m_pSC->GetFullscreenState(&bFS2, nullptr);
				DXGI_SWAP_CHAIN_DESC1 sd = {};
				m_pSC->GetDesc1(&sd);
				DLog(L"CWinStereoPresenter: Present 0x%08x : fullscreen state %d, swap chain %ux%u stereo %d buffers %u flags 0x%x, device removed reason 0x%08x, thread %u", hr, bFS2, sd.Width, sd.Height, sd.Stereo, sd.BufferCount, sd.Flags, m_pDev->GetDeviceRemovedReason(), GetCurrentThreadId());
			}
		}
		if (m_kind == KindFullscreen) {
			BOOL bFS = FALSE;
			m_pSC->GetFullscreenState(&bFS, nullptr);
			if (!bFS && !m_bBorderless && !m_bFSLost.exchange(true)) {
				DLog(L"CWinStereoPresenter: Present 0x%08x, the swap chain is no longer fullscreen", hr);
				RequestApply();
			}
		}
		if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
			// MPC-3D: a dropped HDMI link (AV receiver or TV switched off and on) can take the device away. Make it again instead of
			// staying in 2D for good; in fullscreen this also counts as a lost fullscreen, so the player recovers the 3D mode.
			if (!m_bDeviceLost.exchange(true)) {
				DLog(L"CWinStereoPresenter: Present : device lost 0x%08x, the device is made again", hr);
				if (m_kind == KindFullscreen) {
					m_bFSLost = true;
				}
				RequestApply();
			}
		}
		(void)why;
		return hr;
	}

	void RequestApply()
	{
		if (m_hWndChild && !m_bPending.exchange(true)) {
			PostMessageW(m_hWndChild, WM_WS_APPLY, 0, 0);
		}
	}
};

// ---------------------------------------------------------------------------------------------------------------

#if defined(_DEBUG_LOGFILE)
void CWinStereoPresenter::Perf(PerfItem item, double value)
{
	struct Sum { unsigned n; double total, lo, hi; };
	static std::mutex s_lock;
	static Sum s_sum[PerfItems] = {};
	static ULONGLONG s_last = 0;

	std::lock_guard<std::mutex> lk(s_lock);
	Sum& s = s_sum[item];
	s.lo = s.n ? std::min(s.lo, value) : value;
	s.hi = s.n ? std::max(s.hi, value) : value;
	s.n++;
	s.total += value;

	const ULONGLONG now = GetTickCount64();
	if (now - s_last < 1000) {
		return;
	}
	s_last = now;
	static const wchar_t* const names[PerfItems] = { L"late", L"queue", L"draw", L"vblank", L"gpu9", L"copy", L"present", L"dropped", L"merged", L"shown", L"error" };
	std::wstring line;
	for (int i = 0; i < PerfItems; i++) {
		if (s_sum[i].n) {
			wchar_t buf[96];
			swprintf_s(buf, L" %s n%u %.1f/%.1f/%.1f", names[i], s_sum[i].n, s_sum[i].lo, s_sum[i].total / s_sum[i].n, s_sum[i].hi);
			line += buf;
		}
		s_sum[i] = {};
	}
	DLog(L"WSPERF (count min/mean/max)%s", line.c_str());
}
#endif

// Crash safety: a player that died while it had Windows' 3D display mode on leaves a registry note; the next player start switches it off.
void CWinStereoPresenter::RecoverStereoSetting()
{
	HKEY hk = nullptr;
	DWORD pid = 0, cb = sizeof(pid), type = 0;
	if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\MPC-3D", 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &hk) != ERROR_SUCCESS) {
		return;
	}
	if (RegQueryValueExW(hk, L"WinStereoEnabledByPid", nullptr, &type, (BYTE*)&pid, &cb) == ERROR_SUCCESS && type == REG_DWORD) {
		bool bAlive = false;
		if (pid != GetCurrentProcessId()) {
			HANDLE hp = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
			if (hp) {
				bAlive = WaitForSingleObject(hp, 0) == WAIT_TIMEOUT;
				CloseHandle(hp);
			}
		}
		if (bAlive) {
			DLog(L"CWinStereoPresenter::RecoverStereoSetting() : process %u that switched Windows' 3D display mode on is still running", pid);
		} else {
			DLog(L"CWinStereoPresenter::RecoverStereoSetting() : process %u switched Windows' 3D display mode on and is gone: switching it off", pid);
			HMODULE hDXGI = LoadLibraryW(L"dxgi.dll");
			typedef HRESULT (WINAPI* PFN)(REFIID, void**);
			PFN pfn = hDXGI ? (PFN)GetProcAddress(hDXGI, "CreateDXGIFactory1") : nullptr;
			CComPtr<IDXGIFactory1> pF;
			if (pfn && SUCCEEDED(pfn(__uuidof(IDXGIFactory1), (void**)&pF))) {
				CComPtr<IDXGIDisplayControl> pDC;
				if (SUCCEEDED(pF->QueryInterface(__uuidof(IDXGIDisplayControl), (void**)&pDC))) {
					pDC->SetStereoEnabled(FALSE);
					DLog(L"CWinStereoPresenter::RecoverStereoSetting() : IsStereoEnabled=%d", pDC->IsStereoEnabled());
				}
			}
			pF.Release();
			if (hDXGI) {
				FreeLibrary(hDXGI);
			}
			RegDeleteValueW(hk, L"WinStereoEnabledByPid");
		}
	}
	RegCloseKey(hk);
}

// see KeepOnDestroy() in the header
static std::mutex g_keptLock;
static bool       g_bKeepOnDestroy = false;

std::shared_ptr<CWinStereoPresenter::Impl>& CWinStereoPresenter::Kept()
{
	static std::shared_ptr<Impl> s_kept;
	return s_kept;
}

void CWinStereoPresenter::SetPlayerFullscreen(bool bFullscreen)
{
	if (bFullscreen && !g_bPlayerFullscreen) {
		g_nPlayerFullscreenEntries++;
	}
	g_bPlayerFullscreen = bFullscreen;
}

void CWinStereoPresenter::SetExclusive(bool bExclusive)
{
	g_bExclusive = bExclusive;
	NV3DProfile::g_bForceExclusive = bExclusive; // one choice for the AMD and the NVIDIA mode
}

bool CWinStereoPresenter::IsExclusive()
{
	return g_bExclusive;
}

void CWinStereoPresenter::SetWasOnMonitor(bool (*pfn)(HWND hWnd, LPCWSTR monitor))
{
	g_pfnWasOnMonitor = pfn;
}

void CWinStereoPresenter::SetHold(bool bHold)
{
	if (g_bHold && !bHold && g_bPlayerFullscreen) {
		g_nPlayerFullscreenEntries++; // for the 3D the fullscreen begins now
	}
	g_bHold = bHold;
}

bool CWinStereoPresenter::IsHeld()
{
	return g_bHold;
}

bool CWinStereoPresenter::IsPlayerFullscreen()
{
	return g_bPlayerFullscreen;
}

HWND CWinStereoPresenter::GetScreenWindow()
{
	return g_hScreenWnd;
}

void CWinStereoPresenter::KeepOnDestroy(bool bKeep)
{
	std::lock_guard<std::mutex> lk(g_keptLock);
	g_bKeepOnDestroy = bKeep;
}

void CWinStereoPresenter::ReleaseKept()
{
	std::shared_ptr<Impl> p;
	{
		std::lock_guard<std::mutex> lk(g_keptLock);
		p.swap(Kept());
	}
	if (p) {
		DLog(L"CWinStereoPresenter::ReleaseKept() : the kept 3D screen was not taken over, closing it");
		p->DestroyAll();
	}
}

CWinStereoPresenter::CWinStereoPresenter()
	: m_p(std::make_shared<Impl>())
{
}

CWinStereoPresenter::~CWinStereoPresenter()
{
	Destroy();
}

bool CWinStereoPresenter::Create(HWND hWndVideo)
{
	if (!m_p->m_bWanted) {
		std::lock_guard<std::mutex> lk(g_keptLock);
		if (Kept() && Kept()->m_hWndVideo == hWndVideo) {
			m_p.swap(Kept()); // this one has no windows yet
			Kept().reset();
			m_p->m_bWanted = true;
			DLog(L"CWinStereoPresenter::Create() : the kept 3D screen is taken over (fullscreen %d)", m_p->m_bInFullscreen.load());
			return true;
		}
	}

	Impl& p = *m_p;
	CWnd* pMain = AfxGetApp() ? AfxGetApp()->m_pMainWnd : nullptr;
	if (!pMain || !pMain->m_hWnd) {
		return false;
	}
	p.m_hWndVideoReq = hWndVideo;
	p.m_bFailed = false;
	if (p.m_bWanted.exchange(true)) {
		return true; // already asked for
	}

	if (GetWindowThreadProcessId(pMain->m_hWnd, nullptr) == GetCurrentThreadId()) {
		p.CreateOnUI();
	} else {
		// the windows must live on the main thread: ask it (no waiting, it may be waiting for this thread)
		DLog(L"CWinStereoPresenter::Create() : from thread %u, the windows are made by the main thread", GetCurrentThreadId());
		pMain->PostMessage(WM_RUN_ON_UI, (WPARAM)&Impl::RunCreateOnUI, (LPARAM) new std::shared_ptr<Impl>(m_p));
	}
	return !p.m_bFailed;
}

void CWinStereoPresenter::Destroy()
{
	{
		std::lock_guard<std::mutex> lk(g_keptLock);
		if (g_bKeepOnDestroy && !Kept() && m_p->m_bWanted && m_p->m_bInFullscreen && !m_p->m_bFailed && !m_p->m_bDeviceLost && !m_p->m_bFSLost) {
			g_bKeepOnDestroy = false;
			m_p->m_bWanted = false;
			m_p->m_bTexturesStale = true; // the next renderer has its own eye textures
			Kept() = m_p;
			m_p = std::make_shared<Impl>();
			DLog(L"CWinStereoPresenter::Destroy() : the 3D screen is kept for the next renderer");
			return;
		}
	}

	Impl& p = *m_p;
	p.m_bWanted = false; // a creation still on its way does nothing
	if (!p.m_hWndChild && !p.m_hWndPopup) {
		p.DestroyAll(); // nothing to ask the UI thread for
		return;
	}
	if (GetCurrentThreadId() == p.m_dwUIThread || !IsWindow(p.m_hWndChild)) {
		p.DestroyAll();
	} else {
		DWORD_PTR res = 0;
		if (!SendMessageTimeoutW(p.m_hWndChild, WM_WS_DESTROY, 0, 0, SMTO_NORMAL, 3000, &res)) {
			DLog(L"CWinStereoPresenter::Destroy() : the UI thread did not answer");
		}
	}
}

bool CWinStereoPresenter::IsUsable() const
{
	return m_p->m_bWanted && !m_p->m_bFailed;
}

void CWinStereoPresenter::SetTarget(const Params& params)
{
	Impl& p = *m_p;
	bool bChanged;
	{
		std::lock_guard<std::mutex> lw(p.m_wantLock);
		bChanged = p.m_want.hWndVideo != params.hWndVideo
				   || p.m_want.luid.LowPart != params.luid.LowPart || p.m_want.luid.HighPart != params.luid.HighPart
				   || !EqualRect(&p.m_want.rcWindow, &params.rcWindow)
				   || p.m_want.bFullscreen != params.bFullscreen
				   || p.m_want.bPlayerFullscreen != params.bPlayerFullscreen
				   || fabs(p.m_want.fps - params.fps) > 0.01;
		if (bChanged) {
			p.m_want = params;
		}
	}
	if (bChanged) {
		p.RequestApply();
	}
}

SIZE CWinStereoPresenter::GetTargetSize() const
{
	return { m_p->m_bufW.load(), m_p->m_bufH.load() };
}

void CWinStereoPresenter::InvalidateTextures()
{
	m_p->m_bTexturesStale = true;
}

LONGLONG CWinStereoPresenter::GetAdvance() const
{
	return m_p->m_llAdvance.load();
}

void CWinStereoPresenter::SetFrameDue(LONGLONG llDue)
{
	m_p->m_llDue = llDue;
}

bool CWinStereoPresenter::IsFullscreen() const
{
	return m_p->m_bInFullscreen.load();
}

HRESULT CWinStereoPresenter::Present(HANDLE hLeft, HANDLE hRight, bool bVSync)
{
	return m_p->Present(hLeft, hRight, bVSync);
}
