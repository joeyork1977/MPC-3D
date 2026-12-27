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

#pragma once

#include <string>
#include <vector>

// MPC-3D: puts other applications' windows back after a frame packed 3D display mode change.
// The frame packed modes (NVIDIA 3D Vision 1920x1080, custom 1920x2205, Windows stereo) shrink the desktop of their monitor; Windows then
// moves every window that no longer fits (to the other monitor) and does not move it back when the 4K desktop returns.
// Capture() is called just before the display mode changes, Restore() once the desktop has its old size again (CMainFrame drives
// both: see CaptureWindowPositions / ScheduleWindowPositionRestore). Only windows of other processes are touched.
class CWindowPositionKeeper
{
public:
	// true from Capture() until Clear() (a second Capture() while pending keeps the first positions)
	bool IsPending() const { return m_bPending; }

	// Records every visible, non minimized top level window of other processes on any monitor, and the desktop rect of every monitor.
	void Capture();

	// true when every monitor that was captured exists and has its captured desktop rect again
	bool DesktopsBack() const;

	// Moves back the captured windows that are somewhere else now. Returns how many it moved. Does not clear the capture.
	int Restore();

	// whether this window was on that monitor (device name) when Capture() was called
	bool WasOnMonitor(HWND hWnd, LPCWSTR monitor) const;

	void Clear();

	// For closing the player: waits for the desktop to settle, restores (twice) and clears. Blocks for up to about 6 seconds.
	void FlushOnExit();

	// Names (file name part, de-duplicated) of the programs running as administrator that have a window on the given monitor. Windows does
	// not let the player move those windows back (Restore() gets "access denied"), so CMainFrame warns about them.
	// pWindows (optional) receives the maximized windows of those programs on the monitor; the windows in pIgnore (optional) are left out
	// of the search (windows the user has accepted already).
	static void FindElevatedOnMonitor(HMONITOR hMonitor, std::vector<std::wstring>& exeNames, std::vector<HWND>* pWindows = nullptr, const std::vector<HWND>* pIgnore = nullptr);

private:
	struct MonitorEntry {
		std::wstring name;
		RECT         rc = {};
	};

	struct WindowEntry {
		HWND            hWnd = nullptr;
		DWORD           pid = 0;
		WINDOWPLACEMENT wp = {};
		RECT            rc = {};
		std::wstring    monitor;
		std::wstring    className;
	};

	static void GetMonitors(std::vector<MonitorEntry>& monitors);
	static std::wstring MonitorNameOf(HWND hWnd);
	static void KeepRestoreSpot(const WindowEntry& we);
	// the window filter shared by Capture() and FindElevatedOnMonitor(): a visible, normal top level window of another process
	static bool IsOtherAppWindow(HWND hWnd, DWORD pidSelf, DWORD& pid, WCHAR (&cls)[128], RECT& rc);

	bool                      m_bPending = false;
	std::vector<MonitorEntry> m_monitors;
	std::vector<WindowEntry>  m_windows;
};
