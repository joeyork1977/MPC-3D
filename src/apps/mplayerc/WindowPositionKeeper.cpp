/*
 * (C) 2026 see Authors.txt
 *
 * This file is part of MPC-BE.
 *
 * MPC-BE is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * MPC-BE is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "stdafx.h"
#include "WindowPositionKeeper.h"

#include <dwmapi.h>
#include <algorithm>

#pragma comment(lib, "dwmapi.lib")

#ifndef DWMWA_CLOAKED
#define DWMWA_CLOAKED 14
#endif

namespace
{
	struct EnumMonitorsData {
		std::vector<std::pair<std::wstring, RECT>>* pList;
	};

	BOOL CALLBACK MonitorEnumProc(HMONITOR hMonitor, HDC, LPRECT, LPARAM lParam)
	{
		auto* pList = reinterpret_cast<EnumMonitorsData*>(lParam)->pList;
		MONITORINFOEXW mi = { sizeof(mi) };
		if (GetMonitorInfoW(hMonitor, &mi)) {
			pList->emplace_back(mi.szDevice, mi.rcMonitor);
		}
		return TRUE;
	}

	struct EnumWindowsData {
		DWORD  pidSelf;
		std::vector<HWND>* pList;
	};

	BOOL CALLBACK WindowEnumProc(HWND hWnd, LPARAM lParam)
	{
		auto* pData = reinterpret_cast<EnumWindowsData*>(lParam);
		pData->pList->push_back(hWnd);
		return TRUE;
	}

	bool EqualRect2(const RECT& a, const RECT& b)
	{
		return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
	}
}

void CWindowPositionKeeper::GetMonitors(std::vector<MonitorEntry>& monitors)
{
	monitors.clear();
	std::vector<std::pair<std::wstring, RECT>> list;
	EnumMonitorsData data = { &list };
	EnumDisplayMonitors(nullptr, nullptr, MonitorEnumProc, reinterpret_cast<LPARAM>(&data));
	for (const auto& item : list) {
		MonitorEntry me;
		me.name = item.first;
		me.rc = item.second;
		monitors.push_back(me);
	}
}

std::wstring CWindowPositionKeeper::MonitorNameOf(HWND hWnd)
{
	MONITORINFOEXW mi = { sizeof(mi) };
	HMONITOR hMonitor = MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST);
	if (hMonitor && GetMonitorInfoW(hMonitor, &mi)) {
		return mi.szDevice;
	}
	return std::wstring();
}

// A maximized window also keeps the place it is restored to. When that place is on another monitor, Windows moves the maximized
// window there at every change of the display mode, so putting only the window back is not enough: it would be moved again the
// next time. The window itself is not touched (not restored, not activated).
void CWindowPositionKeeper::KeepRestoreSpot(const WindowEntry& we)
{
	if (we.wp.showCmd != SW_SHOWMAXIMIZED) {
		return;
	}
	WINDOWPLACEMENT wp = { sizeof(wp) };
	if (!GetWindowPlacement(we.hWnd, &wp) || wp.showCmd != SW_SHOWMAXIMIZED) {
		return;
	}
	const HMONITOR hMonitor = MonitorFromRect(&we.rc, MONITOR_DEFAULTTONEAREST);
	if (MonitorFromRect(&wp.rcNormalPosition, MONITOR_DEFAULTTONEAREST) == hMonitor) {
		return;
	}

	RECT rc = we.wp.rcNormalPosition; // where it was before the display change
	if (MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST) != hMonitor) {
		// on the other monitor already then: the same size, in the middle of the monitor the window is on
		MONITORINFO mi = { sizeof(mi) };
		if (!GetMonitorInfoW(hMonitor, &mi)) {
			return;
		}
		const LONG maxW = mi.rcWork.right - mi.rcWork.left;
		const LONG maxH = mi.rcWork.bottom - mi.rcWork.top;
		const LONG w = std::clamp(rc.right - rc.left, std::min(200L, maxW), maxW);
		const LONG h = std::clamp(rc.bottom - rc.top, std::min(150L, maxH), maxH);
		rc.left = mi.rcWork.left + (maxW - w) / 2;
		rc.top = mi.rcWork.top + (maxH - h) / 2;
		rc.right = rc.left + w;
		rc.bottom = rc.top + h;
	}
	wp.rcNormalPosition = rc;
	wp.showCmd = SW_SHOWNA; // stays maximized, not activated
	wp.flags = WPF_ASYNCWINDOWPLACEMENT;
	const BOOL bOk = SetWindowPlacement(we.hWnd, &wp);
	DLog(L"CWindowPositionKeeper::KeepRestoreSpot() : %s window of process %u, restored place %d,%d-%d,%d (error %u)", we.className.c_str(), we.pid,
		 rc.left, rc.top, rc.right, rc.bottom, bOk ? 0 : GetLastError());
}

bool CWindowPositionKeeper::IsOtherAppWindow(HWND hWnd, DWORD pidSelf, DWORD& pid, WCHAR (&cls)[128], RECT& rc)
{
	if (!IsWindowVisible(hWnd) || IsIconic(hWnd)) {
		return false;
	}

	pid = 0;
	GetWindowThreadProcessId(hWnd, &pid);
	if (!pid || pid == pidSelf) {
		return false; // the player's own windows
	}

	BOOL bCloaked = FALSE;
	if (SUCCEEDED(DwmGetWindowAttribute(hWnd, DWMWA_CLOAKED, &bCloaked, sizeof(bCloaked))) && bCloaked) {
		return false; // other virtual desktop, hidden UWP window
	}

	const LONG_PTR exStyle = GetWindowLongPtrW(hWnd, GWL_EXSTYLE);
	if ((exStyle & WS_EX_TOOLWINDOW) && !(exStyle & WS_EX_APPWINDOW)) {
		return false;
	}

	cls[0] = 0;
	GetClassNameW(hWnd, cls, 128);
	if (!wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd")) {
		return false; // the shell
	}

	rc = {};
	if (!GetWindowRect(hWnd, &rc) || rc.right - rc.left <= 0 || rc.bottom - rc.top <= 0) {
		return false;
	}
	return true;
}

void CWindowPositionKeeper::FindElevatedOnMonitor(HMONITOR hMonitor, std::vector<std::wstring>& exeNames, std::vector<HWND>* pWindows, const std::vector<HWND>* pIgnore)
{
	exeNames.clear();
	if (pWindows) {
		pWindows->clear();
	}
	if (!hMonitor) {
		return;
	}

	const DWORD pidSelf = GetCurrentProcessId();
	std::vector<HWND> all;
	EnumWindowsData data = { pidSelf, &all };
	EnumWindows(WindowEnumProc, reinterpret_cast<LPARAM>(&data));

	// the processes that have a window on this monitor
	std::vector<DWORD> pids;
	std::vector<std::pair<DWORD, HWND>> pidWindows; // the maximized windows found, with their process
	for (HWND hWnd : all) {
		if (pIgnore && std::find(pIgnore->cbegin(), pIgnore->cend(), hWnd) != pIgnore->cend()) {
			continue;
		}
		DWORD pid = 0;
		WCHAR cls[128] = {};
		RECT rc = {};
		if (!IsOtherAppWindow(hWnd, pidSelf, pid, cls, rc) || MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST) != hMonitor) {
			continue;
		}
		if (!IsZoomed(hWnd)) {
			continue; // Windows moves only maximized windows to another display when the desktop shrinks; the others stay
		}
		if (std::find(pids.cbegin(), pids.cend(), pid) == pids.cend()) {
			pids.push_back(pid);
		}
		pidWindows.emplace_back(pid, hWnd);
	}

	// a player that is not elevated itself cannot open the token of an elevated process (access denied)
	bool bSelfElevated = false;
	{
		HANDLE hSelfToken = nullptr;
		if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hSelfToken)) {
			TOKEN_ELEVATION te = {};
			DWORD cb = 0;
			if (GetTokenInformation(hSelfToken, TokenElevation, &te, sizeof(te), &cb)) {
				bSelfElevated = !!te.TokenIsElevated;
			}
			CloseHandle(hSelfToken);
		}
	}

	for (const DWORD pid : pids) {
		HANDLE hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
		if (!hProcess) {
			continue; // unknown: not reported
		}

		bool bElevated = false;
		HANDLE hToken = nullptr;
		if (OpenProcessToken(hProcess, TOKEN_QUERY, &hToken)) {
			TOKEN_ELEVATION te = {};
			DWORD cb = 0;
			if (GetTokenInformation(hToken, TokenElevation, &te, sizeof(te), &cb)) {
				bElevated = !!te.TokenIsElevated;
			}
			CloseHandle(hToken);
		} else if (GetLastError() == ERROR_ACCESS_DENIED && !bSelfElevated) {
			// the process opened but its token did not: it runs with more rights than the player (as administrator), the very
			// case the warning is for
			bElevated = true;
		}

		if (bElevated && pWindows) {
			for (const auto& [wndPid, hWnd] : pidWindows) {
				if (wndPid == pid) {
					pWindows->push_back(hWnd);
				}
			}
		}
		if (bElevated) {
			WCHAR path[MAX_PATH * 2] = {};
			DWORD len = (DWORD)std::size(path);
			if (QueryFullProcessImageNameW(hProcess, 0, path, &len)) {
				const WCHAR* name = wcsrchr(path, L'\\');
				name = name ? name + 1 : path;
				const bool bHave = std::any_of(exeNames.cbegin(), exeNames.cend(), [name](const std::wstring& n) { return !_wcsicmp(n.c_str(), name); });
				if (!bHave) {
					exeNames.emplace_back(name);
				}
			}
		}
		CloseHandle(hProcess);
	}
}

void CWindowPositionKeeper::Capture()
{
	if (m_bPending) {
		DLog(L"CWindowPositionKeeper::Capture() : already pending (%u windows), keeping the first positions", (UINT)m_windows.size());
		return;
	}

	m_monitors.clear();
	m_windows.clear();
	GetMonitors(m_monitors);

	const DWORD pidSelf = GetCurrentProcessId();
	std::vector<HWND> all;
	EnumWindowsData data = { pidSelf, &all };
	EnumWindows(WindowEnumProc, reinterpret_cast<LPARAM>(&data));

	for (HWND hWnd : all) {
		DWORD pid = 0;
		WCHAR cls[128] = {};
		RECT rc = {};
		if (!IsOtherAppWindow(hWnd, pidSelf, pid, cls, rc)) {
			continue;
		}

		WindowEntry we;
		we.hWnd = hWnd;
		we.pid = pid;
		we.wp.length = sizeof(we.wp);
		if (!GetWindowPlacement(hWnd, &we.wp)) {
			continue;
		}
		we.rc = rc;
		we.monitor = MonitorNameOf(hWnd);
		we.className = cls;
		m_windows.push_back(we);
	}

	// a window with an owner that is listed moves with (or is positioned by) its owner: not listed itself
	m_windows.erase(std::remove_if(m_windows.begin(), m_windows.end(), [this](const WindowEntry& we) {
		HWND hOwner = GetWindow(we.hWnd, GW_OWNER);
		if (!hOwner) {
			return false;
		}
		return std::any_of(m_windows.begin(), m_windows.end(), [hOwner](const WindowEntry& o) { return o.hWnd == hOwner; });
	}), m_windows.end());

	m_bPending = true;
	DLog(L"CWindowPositionKeeper::Capture() : %u windows on %u monitors", (UINT)m_windows.size(), (UINT)m_monitors.size());
}

bool CWindowPositionKeeper::DesktopsBack() const
{
	std::vector<MonitorEntry> now;
	GetMonitors(now);

	for (const auto& mon : m_monitors) {
		auto it = std::find_if(now.cbegin(), now.cend(), [&mon](const MonitorEntry& n) { return n.name == mon.name; });
		if (it == now.cend() || !EqualRect2(it->rc, mon.rc)) {
			return false;
		}
	}
	return true;
}

bool CWindowPositionKeeper::WasOnMonitor(HWND hWnd, LPCWSTR monitor) const
{
	return m_bPending && std::any_of(m_windows.cbegin(), m_windows.cend(), [&](const WindowEntry& we) { return we.hWnd == hWnd && we.monitor == monitor; });
}

int CWindowPositionKeeper::Restore()
{
	if (!m_bPending) {
		return 0;
	}

	int nMoved = 0;
	for (const auto& we : m_windows) {
		if (!IsWindow(we.hWnd)) {
			continue;
		}
		DWORD pid = 0;
		GetWindowThreadProcessId(we.hWnd, &pid);
		if (pid != we.pid) {
			continue; // the handle was reused
		}
		if (IsIconic(we.hWnd) || IsHungAppWindow(we.hWnd)) {
			continue; // minimized since (the user's doing), or an application that would block us
		}

		RECT rcNow = {};
		if (!GetWindowRect(we.hWnd, &rcNow)) {
			continue;
		}
		const bool bWasMax = we.wp.showCmd == SW_SHOWMAXIMIZED;
		WINDOWPLACEMENT wpNow = { sizeof(wpNow) };
		if (!GetWindowPlacement(we.hWnd, &wpNow)) {
			continue;
		}
		const bool bIsMax = wpNow.showCmd == SW_SHOWMAXIMIZED;

		if (bWasMax != bIsMax) {
			continue; // maximized or restored by the user since: not Windows' doing
		}
		if (EqualRect2(rcNow, we.rc) && MonitorNameOf(we.hWnd) == we.monitor) {
			KeepRestoreSpot(we);
			continue; // was not moved
		}

		BOOL bOk = TRUE;
		if (bWasMax) {
			// still maximized, on the monitor Windows moved it to: slide it back to its captured (maximized) rect as it is. Not
			// restored and maximized again: that activates it (in front of the player) and some applications (Electron ones such
			// as Chrome) then keep drawing at the restored size. Asynchronous, so a hung application cannot block the player.
			bOk = SetWindowPos(we.hWnd, nullptr, we.rc.left, we.rc.top, we.rc.right - we.rc.left, we.rc.bottom - we.rc.top,
							   SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
		} else {
			// asynchronous: a hung application cannot block the player
			bOk = SetWindowPos(we.hWnd, nullptr, we.rc.left, we.rc.top, we.rc.right - we.rc.left, we.rc.bottom - we.rc.top,
							   SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
		}

		if (bOk) {
			KeepRestoreSpot(we);
			nMoved++;
			DLog(L"CWindowPositionKeeper::Restore() : moved back %s window of process %u%s", we.className.c_str(), we.pid, bWasMax ? L" (maximized)" : L"");
		} else {
			// error 5 (access denied): the window belongs to a program running as administrator, which Windows does not
			// let a normal program move
			const DWORD err = GetLastError();
			DLog(L"CWindowPositionKeeper::Restore() : could not move %s window of process %u (error %u%s)", we.className.c_str(), we.pid, err, err == ERROR_ACCESS_DENIED ? L", runs as administrator" : L"");
		}
	}

	DLog(L"CWindowPositionKeeper::Restore() : %d of %u windows moved back", nMoved, (UINT)m_windows.size());
	return nMoved;
}

void CWindowPositionKeeper::Clear()
{
	m_bPending = false;
	m_windows.clear();
	m_monitors.clear();
}

void CWindowPositionKeeper::FlushOnExit()
{
	if (!m_bPending) {
		return;
	}

	// the same settle logic as the timers of the main window, as a blocking wait: the window is going away
	const ULONGLONG start = GetTickCount64();
	while (!DesktopsBack() && GetTickCount64() - start < 4000) {
		Sleep(100);
	}
	if (DesktopsBack()) {
		Sleep(700);
		Restore();
		Sleep(1300);
		Restore();
	} else {
		DLog(L"CWindowPositionKeeper::FlushOnExit() : the desktop did not get its old size back, windows are left as they are");
	}
	Clear();
}
