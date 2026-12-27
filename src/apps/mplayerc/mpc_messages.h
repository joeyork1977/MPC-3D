/*
 * (C) 2022-2025 see Authors.txt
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

enum : UINT {
	WM_HANDLE_CMDLINE   = WM_USER + 300,
	WM_DXVASTATE_CHANGE = WM_USER + 301,
	WM_OSD_HIDE         = WM_USER + 1001,
	WM_OSD_DRAW         = WM_USER + 1002,

	WM_RESIZE_DEVICE    = WM_APP + 1,
	WM_RESET_DEVICE,
	WM_GRAPHNOTIFY      = WM_RESET_DEVICE + 1,
	WM_TUNER_SCAN_PROGRESS,
	WM_TUNER_SCAN_END,
	WM_TUNER_STATS,
	WM_TUNER_NEW_CHANNEL,
	WM_POSTOPEN,
	WM_SAVESETTINGS,
	WM_BDNAV,
	WM_INFO_NO_JAVA,        // show the "BD-J menus need Java" dialog (posted, shown outside the open sequence)
	WM_INFO_NO_3DVISION,    // show the "frame packed 3D needs NVIDIA 3D Vision" dialog
	WM_INFO_NO_FPCUSTOM,    // show the "frame packed (custom resolution) needs a 1920x2205 display mode" dialog
	WM_RUN_ON_UI,           // runs a callback on the main thread: wParam = void (*)(LPARAM), lParam = its argument (posted by other threads)
	WM_INFO_WINSTEREO,      // Windows stereo 3D status from the renderer (kind 0 none, 1 stereo fullscreen, 2 stereo fullscreen lost, 3 new or resized screen: repaint if paused): wParam = kind | rate * 1000 << 8, lParam = MAKELPARAM(width, height)
	WM_WINSTEREO_FS,        // Windows stereo presenter: wParam 1 = about to change the display mode (fullscreen / 3D display mode on), 0 = left it, 2 = another program became active and it is about to leave. Sent on the main thread, else posted

	SETPAGEFOCUS            = WM_APP + 252,
	EDIT_BUTTON_LEFTCLICKED = WM_APP + 842,
	WM_MPCVR_SWITCH_FULLSCREEN = WM_APP + 4096,
	WM_RESTORE,
};
