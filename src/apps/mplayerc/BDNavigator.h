/*
 * (C) 2026 see Authors.txt
 *
 * This file is part of MPC-3D (based on MPC-BE).
 *
 * MPC-3D is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * MPC-3D is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#pragma once

#include <thread>
#include <mutex>
#include <atomic>
#include <vector>
#include <map>
#include "libbluray/bluray.h"
#include "libbluray/overlay.h"

// Blu-ray disc navigation (menus, HDMV and BD-J) with libbluray (LGPL, loaded at run time).
//
// libbluray runs the disc's navigation program and decodes the menu graphics; the player itself keeps playing the
// playlists with its own splitter (which handles the MVC 3D streams). libbluray reads the same playlist "in the
// shadow", kept slightly ahead of the player's position, and tells the player through WM_BDNAV which playlist to
// open or where to seek. Menu graphics are composited into one ARGB image (GetOverlay) for the renderer.

// WM_BDNAV notifications (wParam), posted to the window given to Open()
enum : WPARAM {
	BDNAV_OPEN_PLAYLIST = 1, // open playlist GetPendingPlaylist() at GetPendingStart(); then call PlaylistOpened()
	BDNAV_SEEK,              // seek to GetPendingStart() in the current playlist
	BDNAV_STILL,             // lParam: 1 = still (keep the last frame), 0 = still off
	BDNAV_MENU,              // lParam: 1 = interactive menu visible
	BDNAV_POPUP,             // lParam: 1 = pop-up menu available
	BDNAV_OVERLAY,           // menu graphics changed, see GetOverlay()
	BDNAV_TITLE,             // lParam: title number (0 = top menu, 0xffff = first play)
	BDNAV_AUDIO_STREAM,      // lParam: primary audio stream number, 1..32
	BDNAV_PG_STREAM,         // lParam: subtitle stream number, 1..255 (0xfff = none)
	BDNAV_PG_ENABLE,         // lParam: 1 = subtitles on, 0 = off
	BDNAV_ERROR,             // lParam: BD_ERROR_* (or 0); navigation stopped
};

class CBDNavigator
{
public:
	struct Settings {
		CString strJavaHome;        // JRE folder for BD-J; empty = libbluray finds one (JAVA_HOME, registry)
		CString strStorageRoot;     // folder for BD-J persistent storage and cache
		CStringA strLanguage = "eng"; // ISO 639-2 for menus, audio and subtitles
		CStringA strCountry = "us";
		int nRegion = 1;            // 1 = A, 2 = B, 4 = C
		bool b3D = true;            // report a 3D capable player and display
	};

	CBDNavigator();
	~CBDNavigator();

	static bool IsLibraryAvailable(CString& error);

	bool Open(HWND hNotify, const CString& discRoot, const Settings& settings, CString& error);
	void Close();
	bool IsOpen() const { return m_bd != nullptr; }

	// player -> navigator (main thread)
	void SetPlayerPosition(REFERENCE_TIME rtPlaylistPos);
	void PlaylistOpened();     // the player did what BDNAV_OPEN_PLAYLIST or BDNAV_SEEK asked for
	void PlayerReachedEnd();   // the player reached the end of the current playlist
	void Key(unsigned key);    // BD_VK_*
	void MouseMove(int x, int y);  // video frame coordinates
	void MouseClick(int x, int y);
	void MenuCall();           // top menu
	void PopupMenu();          // toggle the pop-up menu

	int GetPendingPlaylist() const { return m_nPendingPlaylist; }
	REFERENCE_TIME GetPendingStart() const { return m_rtPendingStart; }
	int GetCurrentPlaylist() const { return m_nCurrentPlaylist; }
	bool IsMenuVisible() const { return m_bMenu; }
	bool IsPopupAvailable() const { return m_bPopup; }
	bool IsStill() const { return m_bStill; }
	bool IsBDJ() const { return m_bBDJ; }
	// Not while a hand-over is pending: the old menu would be drawn over the next playlist.
	bool IsOverlayVisible() const { return m_bFrontVisible && !m_bHandover; }
	bool IsHandoverPending() const { return m_bHandover; } // libbluray is already in the next playlist, the player not yet

	// PID of the PG (subtitle) stream with the disc's stream number n (1-based, STN table order) in a playlist.
	// Known for the playlists libbluray has entered; false otherwise.
	bool GetPgStreamPid(int nPlaylist, int n, WORD& pid);

	// composited menu graphics, premultiplied ARGB; false = nothing to show
	bool GetOverlay(std::vector<DWORD>& argb, int& width, int& height);

private:
	BLURAY* m_bd = nullptr;
	HWND    m_hNotify = nullptr;
	bool    m_bBDJ = false;

	std::thread       m_thread;
	std::atomic_bool  m_bStop = false;
	void ThreadProc();
	void HandleEvent(const BD_EVENT& ev);
	void Post(WPARAM code, LPARAM value = 0);

	// pacing and playlist hand-over
	std::atomic<REFERENCE_TIME> m_rtPlayer = 0;
	std::atomic_bool m_bPlayerBusy = false;   // the player is opening a playlist
	std::atomic_bool m_bPlayerAtEnd = false;
	std::atomic_int  m_nPendingPlaylist = -1;
	std::atomic<REFERENCE_TIME> m_rtPendingStart = 0;
	std::atomic_int  m_nCurrentPlaylist = -1;
	std::atomic_bool m_bHandover = false;
	enum class Pending { None, Open, Seek };
	// Pending change that libbluray has made and the player has not yet followed: a new playlist (Open) or a seek.
	// m_bHandover is set from the event until the player has taken over.
	Pending  m_pending = Pending::None;
	bool     m_bPendingNeedsData = false;     // the start time is known once data of the new position is read
	bool     m_bPendingAtEnd = false;         // hand over only when the player reached the end (natural playlist end)
	bool     m_bPosted = false;               // the hand-over was posted, waiting for PlaylistOpened()
	uint64_t m_nCurDuration = 0;              // 90 kHz, playlist libbluray reads
	uint64_t m_nLastTell = 0;                 // 90 kHz
	std::atomic<ULONGLONG> m_nLastInput = 0;  // GetTickCount64() of the last key or click

	// playlist time -> stream timestamp, for bd_set_scr() (clips of the playlist the player has open)
	struct ClipTime { uint64_t start, in, out; };
	std::vector<ClipTime> m_clips;
	int m_nClipsPlaylist = -1;
	int64_t PlaylistTimeToPts(int64_t t90k);

	std::atomic_bool m_bMenu = false;
	std::atomic_bool m_bPopup = false;
	std::atomic_bool m_bStill = false;

	// PG stream PIDs in STN table order, per playlist (filled on the navigation thread, read on the main thread)
	std::mutex m_pgLock;
	std::map<int, std::vector<WORD>> m_pgPids;

	// menu graphics
	struct Plane {
		int w = 0, h = 0;
		std::vector<DWORD> pix; // straight ARGB
	};
	std::mutex m_overlayLock;
	Plane m_hdmv[2];            // [0] PG, [1] IG (HDMV, decoded from RLE)
	Plane m_argb[2];            // [0] PG, [1] IG (BD-J)
	std::vector<DWORD> m_front; // composited, premultiplied
	int m_frontW = 0, m_frontH = 0;
	std::atomic_bool m_bFrontVisible = false;

	static void OverlayProc(void* handle, const struct bd_overlay_s* ov);
	static void ArgbOverlayProc(void* handle, const struct bd_argb_overlay_s* ov);
	void OnOverlay(const struct bd_overlay_s* ov);
	void OnArgbOverlay(const struct bd_argb_overlay_s* ov);
	void Publish(); // m_overlayLock held
};
