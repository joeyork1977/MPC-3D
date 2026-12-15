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

#include "stdafx.h"
#include "BDNavigator.h"
#include "mpc_messages.h"
#include "libbluray/keys.h"
#include "libbluray/player_settings.h"
#include "DSUtil/FileHandle.h"

// libbluray is loaded at run time (LGPL: it stays a separate, replaceable DLL)
#define LIBBLURAY_DLL L"libbluray-4.dll"

namespace {
	// Run-time binding of the libbluray entry points we use. Load() is tried once; a failure is cached in
	// "error" and shown to the user. Only the functions listed here are needed, so a libbluray build that lacks one is rejected.
	struct LibBluray {
		HMODULE hModule = nullptr;
		bool    bTried  = false;
		CString error;

		decltype(&::bd_open)                       open = nullptr;
		decltype(&::bd_close)                      close = nullptr;
		decltype(&::bd_get_disc_info)              get_disc_info = nullptr;
		decltype(&::bd_set_player_setting)         set_player_setting = nullptr;
		decltype(&::bd_set_player_setting_str)     set_player_setting_str = nullptr;
		decltype(&::bd_register_overlay_proc)      register_overlay_proc = nullptr;
		decltype(&::bd_register_argb_overlay_proc) register_argb_overlay_proc = nullptr;
		decltype(&::bd_play)                       play = nullptr;
		decltype(&::bd_read_ext)                   read_ext = nullptr;
		decltype(&::bd_read_skip_still)            read_skip_still = nullptr;
		decltype(&::bd_get_event)                  get_event = nullptr;
		decltype(&::bd_tell_time)                  tell_time = nullptr;
		decltype(&::bd_get_playlist_info)          get_playlist_info = nullptr;
		decltype(&::bd_free_title_info)            free_title_info = nullptr;
		decltype(&::bd_set_scr)                    set_scr = nullptr;
		decltype(&::bd_user_input)                 user_input = nullptr;
		decltype(&::bd_mouse_select)               mouse_select = nullptr;
		decltype(&::bd_menu_call)                  menu_call = nullptr;

		bool Load()
		{
			if (bTried) {
				return hModule != nullptr;
			}
			bTried = true;

			// beside the player (the BD-J jar libbluray-j2se-*.jar must be there too)
			const CString path = GetProgramDir() + LIBBLURAY_DLL;
			HMODULE h = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
			if (!h) {
				error.Format(L"%s could not be loaded (error %u).", LIBBLURAY_DLL, GetLastError());
				return false;
			}

			bool ok = true;
			auto get = [&](auto& fn, const char* name) {
				fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(GetProcAddress(h, name));
				if (!fn) {
					ok = false;
					error.Format(L"%s: function %S is missing.", LIBBLURAY_DLL, name);
				}
			};
			get(open, "bd_open");
			get(close, "bd_close");
			get(get_disc_info, "bd_get_disc_info");
			get(set_player_setting, "bd_set_player_setting");
			get(set_player_setting_str, "bd_set_player_setting_str");
			get(register_overlay_proc, "bd_register_overlay_proc");
			get(register_argb_overlay_proc, "bd_register_argb_overlay_proc");
			get(play, "bd_play");
			get(read_ext, "bd_read_ext");
			get(read_skip_still, "bd_read_skip_still");
			get(get_event, "bd_get_event");
			get(tell_time, "bd_tell_time");
			get(get_playlist_info, "bd_get_playlist_info");
			get(free_title_info, "bd_free_title_info");
			get(set_scr, "bd_set_scr");
			get(user_input, "bd_user_input");
			get(mouse_select, "bd_mouse_select");
			get(menu_call, "bd_menu_call");

			if (!ok) {
				FreeLibrary(h);
				return false;
			}
			// never unloaded: BD-J leaves JVM threads that call back into the DLL
			hModule = h;
			return true;
		}
	};

	LibBluray s_lib;

	// REFERENCE_TIME (100 ns) <-> the 90 kHz ticks libbluray and the disc use
	inline int64_t RtTo90k(REFERENCE_TIME rt) { return rt * 9 / 1000; }
	inline REFERENCE_TIME Rt90kTo(uint64_t t) { return (REFERENCE_TIME)(t * 1000 / 9); }

	// Palette entry of an HDMV graphics object to straight (not premultiplied) ARGB; T is the alpha.
	inline DWORD YCrCbToARGB(const BD_PG_PALETTE_ENTRY& e)
	{
		// BT.709, limited range (HD graphics)
		const double y  = 1.164 * (e.Y - 16);
		const double cb = e.Cb - 128.0;
		const double cr = e.Cr - 128.0;
		auto clip = [](double v) { return (DWORD)(v < 0 ? 0 : v > 255 ? 255 : v + 0.5); };
		const DWORD r = clip(y + 1.793 * cr);
		const DWORD g = clip(y - 0.213 * cb - 0.533 * cr);
		const DWORD b = clip(y + 2.112 * cb);
		return ((DWORD)e.T << 24) | (r << 16) | (g << 8) | b;
	}

	// Pacing of the shadow read: libbluray is only allowed to run this far ahead of the player (see ThreadProc),
	// because its menu timing and BD-J animations follow the position it has read to.
	const uint64_t kReadAhead = 2 * 90000; // keep libbluray at most 2 s ahead of the player
	const size_t   kReadSize  = 6144 * 16;
}

CBDNavigator::CBDNavigator()
{
}

CBDNavigator::~CBDNavigator()
{
	Close();
}

bool CBDNavigator::IsLibraryAvailable(CString& error)
{
	if (!s_lib.Load()) {
		error = s_lib.error;
		return false;
	}
	return true;
}

// Starts the disc navigation (main thread). Fails with a user readable message if libbluray, the disc, AACS/BD+
// or the Java runtime for BD-J is missing. On success the navigation thread runs and posts WM_BDNAV to hNotify.
bool CBDNavigator::Open(HWND hNotify, const CString& discRoot, const Settings& settings, CString& error)
{
	Close();

	if (!IsLibraryAvailable(error)) {
		return false;
	}

	CStringA root = WStrToUTF8(discRoot);
	m_bd = s_lib.open(root, nullptr);
	if (!m_bd) {
		error.Format(L"libbluray could not open %s.", discRoot.GetString());
		return false;
	}

	const BLURAY_DISC_INFO* info = s_lib.get_disc_info(m_bd);
	if (!info || !info->bluray_detected) {
		error = L"This is not a Blu-ray disc.";
		Close();
		return false;
	}
	if ((info->aacs_detected && !info->aacs_handled) || (info->bdplus_detected && !info->bdplus_handled)) {
		error = L"The disc is encrypted (AACS / BD+); menus are not available.";
		Close();
		return false;
	}
	m_bBDJ = info->bdj_detected != 0;
	if (m_bBDJ && !info->bdj_handled) {
		// no usable Java: BD-J titles cannot run
		error = L"This disc uses Java (BD-J) menus, but no Java runtime was found.";
		Close();
		return false;
	}

	// What the disc sees as the player: language, region, no parental limit, and (3D) a Profile 5 player with a 3D capable
	// 1080p display that prefers 3D, so 3D discs pick their MVC titles and 3D menus. UO restriction level 1 is far below
	// "compliant": the disc's own user-operation prohibitions are mostly not enforced, so the keys and mouse always reach the menu.
	// player settings
	s_lib.set_player_setting_str(m_bd, BLURAY_PLAYER_SETTING_AUDIO_LANG, settings.strLanguage);
	s_lib.set_player_setting_str(m_bd, BLURAY_PLAYER_SETTING_PG_LANG, settings.strLanguage);
	s_lib.set_player_setting_str(m_bd, BLURAY_PLAYER_SETTING_MENU_LANG, settings.strLanguage);
	s_lib.set_player_setting_str(m_bd, BLURAY_PLAYER_SETTING_COUNTRY_CODE, settings.strCountry);
	s_lib.set_player_setting(m_bd, BLURAY_PLAYER_SETTING_REGION_CODE, settings.nRegion);
	s_lib.set_player_setting(m_bd, BLURAY_PLAYER_SETTING_PARENTAL, 99);
	s_lib.set_player_setting(m_bd, BLURAY_PLAYER_SETTING_UO_RESTRICTION_LEVEL, 1);
	if (settings.b3D) {
		s_lib.set_player_setting(m_bd, BLURAY_PLAYER_SETTING_3D_CAP, 0xffffffff);
		s_lib.set_player_setting(m_bd, BLURAY_PLAYER_SETTING_DISPLAY_CAP, BLURAY_DCAP_1080p_720p_3D);
		s_lib.set_player_setting(m_bd, BLURAY_PLAYER_SETTING_OUTPUT_PREFER, BLURAY_OUTPUT_PREFER_3D);
		s_lib.set_player_setting(m_bd, BLURAY_PLAYER_SETTING_PLAYER_PROFILE, BLURAY_PLAYER_PROFILE_5_v2_4);
	}
	if (!settings.strJavaHome.IsEmpty()) {
		s_lib.set_player_setting_str(m_bd, BLURAY_PLAYER_JAVA_HOME, WStrToUTF8(settings.strJavaHome));
	}
	if (!settings.strStorageRoot.IsEmpty()) {
		CString persistent = settings.strStorageRoot + L"\\persistent\\";
		CString cache = settings.strStorageRoot + L"\\cache\\";
		SHCreateDirectoryExW(nullptr, persistent, nullptr);
		SHCreateDirectoryExW(nullptr, cache, nullptr);
		s_lib.set_player_setting_str(m_bd, BLURAY_PLAYER_PERSISTENT_ROOT, WStrToUTF8(persistent));
		s_lib.set_player_setting_str(m_bd, BLURAY_PLAYER_CACHE_ROOT, WStrToUTF8(cache));
	}

	// Menu graphics arrive on the navigation thread: HDMV menus as RLE planes, BD-J as ARGB planes.
	s_lib.register_overlay_proc(m_bd, this, OverlayProc);
	s_lib.register_argb_overlay_proc(m_bd, this, ArgbOverlayProc, nullptr);

	// Reset the hand-over state machine (see the members in the header) for the new disc.
	m_hNotify = hNotify;
	m_bStop = false;
	m_bPlayerBusy = false;
	m_bPlayerAtEnd = false;
	m_nPendingPlaylist = -1;
	m_nCurrentPlaylist = -1;
	m_pending = Pending::None;
	m_bPosted = false;
	m_nCurDuration = m_nLastTell = 0;
	m_bMenu = m_bPopup = m_bStill = false;
	{
		std::lock_guard<std::mutex> lock(m_pgLock);
		m_pgPids.clear();
	}

	if (!s_lib.play(m_bd)) {
		error = L"libbluray could not start the disc's navigation.";
		Close();
		return false;
	}

	m_thread = std::thread([this] { ThreadProc(); });
	return true;
}

// Stops the navigation thread first (it may be inside libbluray), then closes the disc and drops the graphics.
// Safe to call when not open and from the destructor.
void CBDNavigator::Close()
{
	DLog(L"CBDNavigator::Close() start");
	m_bStop = true;
	if (m_thread.joinable()) {
		m_thread.join();
	}
	if (m_bd) {
		s_lib.close(m_bd);
		m_bd = nullptr;
	}
	m_hNotify = nullptr;

	std::lock_guard<std::mutex> lock(m_overlayLock);
	for (auto& p : m_hdmv) { p = Plane(); }
	for (auto& p : m_argb) { p = Plane(); }
	m_front.clear();
	m_frontW = m_frontH = 0;
	m_bFrontVisible = false;
}

// Notifies the main window. PostMessage: never blocks the navigation thread, which must keep libbluray moving.
void CBDNavigator::Post(WPARAM code, LPARAM value)
{
	DLog(L"CBDNavigator::Post(%u, %d) pending pl %d start %I64d", (unsigned)code, (int)value, m_nPendingPlaylist.load(), m_rtPendingStart.load());
	if (m_hNotify) {
		PostMessageW(m_hNotify, WM_BDNAV, code, value);
	}
}

// Main thread. Lets the player map a disc subtitle stream number (STN order) to the PID the splitter exposes.
bool CBDNavigator::GetPgStreamPid(int nPlaylist, int n, WORD& pid)
{
	std::lock_guard<std::mutex> lock(m_pgLock);
	const auto it = m_pgPids.find(nPlaylist);
	if (it == m_pgPids.cend() || n < 1 || (size_t)n > it->second.size()) {
		return false;
	}
	pid = it->second[n - 1];
	return true;
}

// player -> navigator

void CBDNavigator::SetPlayerPosition(REFERENCE_TIME rtPlaylistPos)
{
	m_rtPlayer = rtPlaylistPos;
}

// The player finished opening what BDNAV_OPEN_PLAYLIST / BDNAV_SEEK asked for: from now on its position is the
// reference again and the navigation thread may read further.
void CBDNavigator::PlaylistOpened()
{
	DLog(L"CBDNavigator::PlaylistOpened() pl %d", m_nPendingPlaylist.load());
	m_rtPlayer = m_rtPendingStart.load();
	m_nCurrentPlaylist = m_nPendingPlaylist.load();
	m_bPlayerAtEnd = false;
	m_bPlayerBusy = false;
}

// Lets a pending playlist change that waits for the natural end of the current playlist go ahead (see ThreadProc).
void CBDNavigator::PlayerReachedEnd()
{
	DLog(L"CBDNavigator::PlayerReachedEnd()");
	m_bPlayerAtEnd = true;
}

// Input goes to libbluray (-1: current time). m_nLastInput lets HandleEvent tell a user jump from a natural playlist end.
void CBDNavigator::Key(unsigned key)
{
	DLog(L"CBDNavigator::Key(%u)", key);
	if (m_bd) {
		m_nLastInput = GetTickCount64();
		s_lib.user_input(m_bd, -1, key);
	}
}

// Coordinates are in the 1920x1080 menu plane, not window pixels; negative means the pointer is off the picture.
void CBDNavigator::MouseMove(int x, int y)
{
	if (m_bd && x >= 0 && y >= 0) {
		s_lib.mouse_select(m_bd, -1, (uint16_t)x, (uint16_t)y);
	}
}

void CBDNavigator::MouseClick(int x, int y)
{
	if (m_bd && x >= 0 && y >= 0) {
		m_nLastInput = GetTickCount64();
		s_lib.mouse_select(m_bd, -1, (uint16_t)x, (uint16_t)y);
		s_lib.user_input(m_bd, -1, BD_VK_MOUSE_ACTIVATE);
	}
}

void CBDNavigator::MenuCall()
{
	if (m_bd) {
		m_nLastInput = GetTickCount64();
		s_lib.menu_call(m_bd, -1);
	}
}

void CBDNavigator::PopupMenu()
{
	Key(BD_VK_POPUP);
}

// navigation thread

// Navigation thread. Each round it (1) tells libbluray the player's current stream time, (2) completes a pending
// playlist change by posting BDNAV_OPEN_PLAYLIST / BDNAV_SEEK, (3) reads the playlist only to drive the navigation
// (the data is discarded: the splitter plays the real stream) and handles the events libbluray raises.
void CBDNavigator::ThreadProc()
{
	SetThreadDescription(GetCurrentThread(), L"MPC-3D Blu-ray navigation");

	std::vector<unsigned char> buf(kReadSize);

	while (!m_bStop) {
		const int64_t player90k = RtTo90k(m_rtPlayer);

		// Clock: libbluray's own clock is the position it has read to, which runs ahead of the player. Setting the SCR
		// to the player's position keeps menu timing and BD-J animation in step with what is on screen.
		if (!m_bPlayerBusy && m_pending == Pending::None) {
			const int64_t scr = PlaylistTimeToPts(player90k);
			if (scr >= 0) {
				s_lib.set_scr(m_bd, scr);
			}
		}

		// Natural end of a playlist: the player has to play out the last frames of the old one before the new one is opened.
		// a playlist change that waits for the player to reach the end of the current one
		if (m_pending != Pending::None && !m_bPendingNeedsData && !m_bPosted && m_bPendingAtEnd && m_bPlayerAtEnd) {
			m_bPosted = true;
			m_bPlayerBusy = true;
			Post(BDNAV_OPEN_PLAYLIST);
		}
		if (m_bPosted && !m_bPlayerBusy) {
			// the player took over: now the menu graphics of this playlist may show
			m_bPosted = false;
			m_pending = Pending::None;
			m_bHandover = false;
			Post(BDNAV_OVERLAY);
		}

		// Read policy: while a change is pending only the data for its start time is needed; otherwise stay at most
		// kReadAhead ahead of the player and not at all while the player is busy opening a playlist.
		bool bRead;
		if (m_pending != Pending::None) {
			bRead = m_bPendingNeedsData;
		} else {
			bRead = !m_bPlayerBusy && (int64_t)m_nLastTell < player90k + (int64_t)kReadAhead;
		}

		BD_EVENT ev = {};
		int ret = 0;
		if (bRead) {
			ret = s_lib.read_ext(m_bd, buf.data(), (int)buf.size(), &ev);
			if (ret < 0) {
				Post(BDNAV_ERROR, 0);
				break;
			}
			if (ev.event != BD_EVENT_NONE) {
				HandleEvent(ev);
			}
		}
		while (!m_bStop && s_lib.get_event(m_bd, &ev) && ev.event != BD_EVENT_NONE) {
			HandleEvent(ev);
		}

		if (ret > 0) {
			m_nLastTell = s_lib.tell_time(m_bd);
			if (m_pending != Pending::None && m_bPendingNeedsData) {
				// the first data of the new position: now the start time is known
				m_bPendingNeedsData = false;
				m_rtPendingStart = Rt90kTo(m_nLastTell);
				if (m_pending != Pending::Seek && m_rtPendingStart < 10000000) {
					// tell_time is the position after this first block, a little past where the playlist starts. Starting
					// there skips the only picture of a one-frame clip (UP's 3D backdrop): nothing is shown, the clip never
					// ends and the disc waits forever. Under a second in, the playlist is played from its beginning.
					DLog(L"CBDNavigator : playlist start %I64d taken as 0", m_rtPendingStart.load());
					m_rtPendingStart = 0;
				}
				if (m_pending == Pending::Seek) {
					m_bPosted = true;
					m_bPlayerBusy = true;
					Post(BDNAV_SEEK);
				} else if (!m_bPendingAtEnd) {
					m_bPosted = true;
					m_bPlayerBusy = true;
					Post(BDNAV_OPEN_PLAYLIST);
				}
			}
		} else {
			// an endless still (a menu waiting for a choice): libbluray has nothing to read until a key is pressed
			Sleep(m_bStill ? 20 : bRead ? 5 : 15);
		}
	}
}

// Playlist time (90 kHz from the start of the playlist, which is what the player reports) to the clip PTS that
// bd_set_scr() expects. The playlist's clip table is cached for the playlist the player has open; time past the end
// of a clip is clamped to its out time. -1 if no playlist is known.
int64_t CBDNavigator::PlaylistTimeToPts(int64_t t90k)
{
	const int nPlaylist = m_nCurrentPlaylist;
	if (nPlaylist != m_nClipsPlaylist) {
		m_nClipsPlaylist = nPlaylist;
		m_clips.clear();
		if (nPlaylist >= 0) {
			if (BLURAY_TITLE_INFO* ti = s_lib.get_playlist_info(m_bd, nPlaylist, 0)) {
				for (uint32_t i = 0; i < ti->clip_count; i++) {
					m_clips.push_back({ ti->clips[i].start_time, ti->clips[i].in_time, ti->clips[i].out_time });
				}
				s_lib.free_title_info(ti);
			}
		}
	}
	for (size_t i = 0; i < m_clips.size(); i++) {
		const ClipTime& c = m_clips[i];
		const uint64_t len = c.out > c.in ? c.out - c.in : 0;
		if ((uint64_t)t90k < c.start + len || i + 1 == m_clips.size()) {
			const int64_t off = std::max<int64_t>(0, t90k - (int64_t)c.start);
			return (int64_t)c.in + std::min<int64_t>(off, (int64_t)len);
		}
	}
	return -1;
}

// Navigation thread. Turns libbluray events into WM_BDNAV messages and into the hand-over state (pending open/seek).
void CBDNavigator::HandleEvent(const BD_EVENT& ev)
{
	if (ev.event != BD_EVENT_CHAPTER && ev.event != BD_EVENT_PLAYMARK && !(ev.event == BD_EVENT_STILL_TIME && m_bStill)) {
		DLog(L"CBDNavigator event %u param %u (tell %I64u, player %I64d, atEnd %d)", ev.event, ev.param, m_nLastTell, m_rtPlayer.load(), (int)m_bPlayerAtEnd.load());
	}
	switch (ev.event) {
		case BD_EVENT_ERROR:
		case BD_EVENT_ENCRYPTED:
			Post(BDNAV_ERROR, ev.event);
			m_bStop = true;
			break;

		case BD_EVENT_TITLE:
			Post(BDNAV_TITLE, ev.param);
			break;

		// The disc started another playlist. The player is still on the old one, so this becomes a pending hand-over:
		// posted at once (jump by the program) or after the player reached the end (natural end), see ThreadProc.
		case BD_EVENT_PLAYLIST: {
			// natural end: libbluray read the old playlist up to its end and no key was pressed just before
			const bool bRecentInput = GetTickCount64() - m_nLastInput < 2000;
			const bool bNearEnd = m_nCurDuration && m_nLastTell + 90000 >= m_nCurDuration;
			// a change during a still is a jump by the disc's program (BD-J menus do this after a short still clip):
			// the player holds the still picture and would never reach the end of it
			const bool bAtEnd = m_nCurrentPlaylist >= 0 && bNearEnd && !bRecentInput && !m_bStill;
			DLog(L"CBDNavigator : playlist %u, %s (near end %d, recent input %d, still %d)", ev.param, bAtEnd ? L"after the player reaches the end" : L"now",
				 (int)bNearEnd, (int)bRecentInput, (int)m_bStill);

			m_pending = Pending::Open;
			m_bHandover = true;
			m_bStill = false;
			m_bPosted = false;
			m_bPendingNeedsData = true;
			m_bPendingAtEnd = bAtEnd;
			m_nPendingPlaylist = (int)ev.param;
			m_rtPendingStart = 0;
			m_nLastTell = 0;

			m_nCurDuration = 0;
			if (BLURAY_TITLE_INFO* ti = s_lib.get_playlist_info(m_bd, ev.param, 0)) {
				m_nCurDuration = ti->duration;
				if (ti->clip_count > 0 && ti->clips) {
					const BLURAY_CLIP_INFO& clip = ti->clips[0];
					std::vector<WORD> pids;
					for (uint32_t i = 0; i < clip.pg_stream_count && clip.pg_streams; i++) {
						pids.push_back(clip.pg_streams[i].pid);
					}
					std::lock_guard<std::mutex> lock(m_pgLock);
					m_pgPids[(int)ev.param] = std::move(pids);
				}
				s_lib.free_title_info(ti);
			}
			break;
		}

		// A seek inside the playlist (a chapter or mark jump); handled like a playlist change that keeps the playlist.
		case BD_EVENT_SEEK:
			if (m_pending == Pending::Open && m_bPendingNeedsData) {
				break; // part of starting the new playlist (at a mark): the first data gives the start
			}
			m_pending = Pending::Seek;
			m_bHandover = true;
			m_bPosted = false;
			m_bPendingNeedsData = true;
			m_bPendingAtEnd = false;
			m_nPendingPlaylist = m_nCurrentPlaylist.load();
			break;

		case BD_EVENT_STILL:
			m_bStill = ev.param != 0;
			Post(BDNAV_STILL, ev.param);
			break;

		case BD_EVENT_STILL_TIME:
			if (ev.param) {
				// timed still: the player does not hold the picture, so do not hold the navigation either
				s_lib.read_skip_still(m_bd);
			} else if (!m_bStill) {
				m_bStill = true;
				Post(BDNAV_STILL, 1);
			}
			break;

		case BD_EVENT_MENU:
			m_bMenu = ev.param != 0;
			Post(BDNAV_MENU, ev.param);
			break;

		case BD_EVENT_POPUP:
			m_bPopup = ev.param != 0;
			Post(BDNAV_POPUP, ev.param);
			break;

		case BD_EVENT_AUDIO_STREAM:
			Post(BDNAV_AUDIO_STREAM, ev.param);
			break;

		case BD_EVENT_PG_TEXTST_STREAM:
			Post(BDNAV_PG_STREAM, ev.param);
			break;

		case BD_EVENT_PG_TEXTST:
			Post(BDNAV_PG_ENABLE, ev.param);
			break;

		default:
			break;
	}
}

// Menu graphics: libbluray draws on up to two planes (PG, IG), once as HDMV RLE images and once as BD-J ARGB.
// The callbacks run on the navigation thread (BD-J: JVM threads), the main thread reads the composed result.
// menu graphics

void CBDNavigator::OverlayProc(void* handle, const struct bd_overlay_s* ov)
{
	static_cast<CBDNavigator*>(handle)->OnOverlay(ov);
}

void CBDNavigator::ArgbOverlayProc(void* handle, const struct bd_argb_overlay_s* ov)
{
	static_cast<CBDNavigator*>(handle)->OnArgbOverlay(ov);
}

// A plane is sized to its bottom right corner (x + w, y + h) because the disc only reports the areas it draws.
static void ResizePlane(std::vector<DWORD>& pix, int& pw, int& ph, int w, int h)
{
	pw = w;
	ph = h;
	pix.assign((size_t)w * h, 0);
}

// HDMV graphics (PG, IG). Updates are only shown on FLUSH/HIDE (Publish), as libbluray draws a menu in several steps.
void CBDNavigator::OnOverlay(const struct bd_overlay_s* ov)
{
	if (!ov) {
		// libbluray closes all planes
		std::lock_guard<std::mutex> lock(m_overlayLock);
		for (auto& p : m_hdmv) { p = Plane(); }
		Publish();
		return;
	}
	if (ov->plane > BD_OVERLAY_IG) {
		return; // background plane: drawn behind the video, not supported
	}

	std::lock_guard<std::mutex> lock(m_overlayLock);
	Plane& p = m_hdmv[ov->plane];

	switch (ov->cmd) {
		case BD_OVERLAY_INIT:
			ResizePlane(p.pix, p.w, p.h, ov->x + ov->w, ov->y + ov->h);
			break;
		case BD_OVERLAY_CLOSE:
			p = Plane();
			Publish();
			break;
		case BD_OVERLAY_CLEAR:
		case BD_OVERLAY_HIDE:
			std::fill(p.pix.begin(), p.pix.end(), 0);
			if (ov->cmd == BD_OVERLAY_HIDE) {
				Publish();
			}
			break;
		case BD_OVERLAY_WIPE:
			for (int y = ov->y; y < ov->y + ov->h && y < p.h; y++) {
				for (int x = ov->x; x < ov->x + ov->w && x < p.w; x++) {
					p.pix[(size_t)y * p.w + x] = 0;
				}
			}
			break;
		case BD_OVERLAY_DRAW:
			if (ov->img && ov->palette) {
				DWORD pal[256];
				for (int i = 0; i < 256; i++) {
					pal[i] = YCrCbToARGB(ov->palette[i]);
				}
				const BD_PG_RLE_ELEM* rle = ov->img;
				for (int y = 0; y < ov->h; y++) {
					const int py = ov->y + y;
					for (int x = 0; x < ov->w; ) {
						const int len = rle->len;
						if (len) {
							const DWORD c = pal[rle->color & 0xff];
							if (py < p.h) {
								for (int i = 0; i < len && x + i < ov->w; i++) {
									const int px = ov->x + x + i;
									if (px < p.w) {
										p.pix[(size_t)py * p.w + px] = c;
									}
								}
							}
							x += len;
						}
						rle++; // a zero-length run ends the line
					}
				}
			}
			break;
		case BD_OVERLAY_FLUSH:
			Publish();
			break;
	}
}

// BD-J graphics, already 32 bit ARGB (stride in pixels).
void CBDNavigator::OnArgbOverlay(const struct bd_argb_overlay_s* ov)
{
	if (!ov) {
		std::lock_guard<std::mutex> lock(m_overlayLock);
		for (auto& p : m_argb) { p = Plane(); }
		Publish();
		return;
	}
	if (ov->plane > BD_OVERLAY_IG) {
		return;
	}

	std::lock_guard<std::mutex> lock(m_overlayLock);
	Plane& p = m_argb[ov->plane];

	switch (ov->cmd) {
		case BD_ARGB_OVERLAY_INIT:
			ResizePlane(p.pix, p.w, p.h, ov->x + ov->w, ov->y + ov->h);
			break;
		case BD_ARGB_OVERLAY_CLOSE:
			p = Plane();
			Publish();
			break;
		case BD_ARGB_OVERLAY_DRAW:
			if (ov->argb) {
				for (int y = 0; y < ov->h; y++) {
					const int py = ov->y + y;
					if (py >= p.h) {
						break;
					}
					const uint32_t* src = ov->argb + (size_t)y * ov->stride;
					for (int x = 0; x < ov->w; x++) {
						const int px = ov->x + x;
						if (px < p.w) {
							p.pix[(size_t)py * p.w + px] = src[x];
						}
					}
				}
			}
			break;
		case BD_ARGB_OVERLAY_FLUSH:
			Publish();
			break;
	}
}

// Composites the four planes into m_front and tells the player (BDNAV_OVERLAY) when what is visible changed.
// m_overlayLock must be held.
void CBDNavigator::Publish()
{
	int w = 0, h = 0;
	for (const Plane* p : { &m_hdmv[0], &m_hdmv[1], &m_argb[0], &m_argb[1] }) {
		w = std::max(w, p->w);
		h = std::max(h, p->h);
	}

	bool bVisible = false;
	if (w && h) {
		m_front.assign((size_t)w * h, 0);
		// PG under IG; within a plane HDMV then BD-J
		for (const Plane* p : { &m_hdmv[0], &m_argb[0], &m_hdmv[1], &m_argb[1] }) {
			for (int y = 0; y < p->h; y++) {
				const DWORD* src = &p->pix[(size_t)y * p->w];
				DWORD* dst = &m_front[(size_t)y * w];
				for (int x = 0; x < p->w; x++) {
					const DWORD s = src[x];
					const DWORD a = s >> 24;
					if (!a) {
						continue;
					}
					bVisible = true;
					// straight alpha source over premultiplied destination
					const DWORD d = dst[x];
					const DWORD ia = 255 - a;
					auto ch = [&](int shift) {
						const DWORD sc = (s >> shift) & 0xff;
						const DWORD dc = (d >> shift) & 0xff;
						return ((sc * a + dc * ia + 127) / 255) << shift;
					};
					const DWORD da = (d >> 24);
					const DWORD oa = a + (da * ia + 127) / 255;
					dst[x] = (oa << 24) | ch(16) | ch(8) | ch(0);
				}
			}
		}
	}

	if (!bVisible) {
		m_front.clear();
	}
	if (bVisible || m_bFrontVisible) {
		m_frontW = w;
		m_frontH = h;
		m_bFrontVisible = bVisible;
		Post(BDNAV_OVERLAY);
	}
}

// Main thread: copy of the composited menu image, premultiplied ARGB, ready for IMPC3DOverlay::SetOverlayARGB.
bool CBDNavigator::GetOverlay(std::vector<DWORD>& argb, int& width, int& height)
{
	std::lock_guard<std::mutex> lock(m_overlayLock);
	if (!m_bFrontVisible || m_front.empty()) {
		argb.clear();
		width = height = 0;
		return false;
	}
	argb = m_front;
	width = m_frontW;
	height = m_frontH;
	return true;
}
