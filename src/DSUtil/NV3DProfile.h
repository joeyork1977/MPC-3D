/*
 * This file is part of MPC-3D, based on MPC-BE.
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

#include <atomic>

// MPC-3D: the two settings of the NVIDIA driver that allow 3D in a window, for this program only. The installer adds them
// (command line /nv3dprofile add) and the uninstaller removes them (/nv3dprofile remove); both need administrator rights.
namespace NV3DProfile
{
	typedef unsigned int U32;
	typedef wchar_t UStr[2048];

#pragma pack(push, 4)
	struct Profile { U32 version; UStr name; U32 gpu; U32 predefined; U32 apps; U32 settings; };
	struct App     { U32 version; U32 predefined; UStr name; UStr friendly; UStr launcher; };
	union  Value   { U32 u; struct { U32 len; unsigned char data[4096]; } b; };
	struct Setting { U32 version; UStr name; U32 id, type, location, isCurrentPredefined, isPredefinedValid; Value predefined, current; };
#pragma pack(pop)
	static_assert(sizeof(Setting) == 0x3020, "NVDRS_SETTING_V1");

	inline constexpr wchar_t ProfileName[] = L"MPC-3D windowed 3D";
	inline constexpr U32 SettingIds[] = { 0x701EB457, 0x70E46F20 }; // StereoProfile, StereoHiddenProfile

	enum class Action { Check, Add, Remove };

	// Check: 0 if both settings are on. Add, Remove: 0 if it is done. Otherwise the error of NVAPI, or 1 without an NVIDIA driver.
	inline int Run(Action action)
	{
		const HMODULE hNvApi = LoadLibraryExW(
#ifdef _WIN64
			L"nvapi64.dll",
#else
			L"nvapi.dll",
#endif
			nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
		const auto pfnQI = hNvApi ? (void* (__cdecl*)(U32))GetProcAddress(hNvApi, "nvapi_QueryInterface") : nullptr;
		if (!pfnQI) {
			return 1;
		}
		const auto call = [pfnQI](U32 id, auto... args) -> int {
			const auto pfn = (int(__cdecl*)(decltype(args)...))pfnQI(id);
			return pfn ? pfn(args...) : 1;
		};
		const auto version = [](auto& t) { t.version = (U32)sizeof(t) | (1 << 16); };

		WCHAR path[MAX_PATH] = {};
		GetModuleFileNameW(nullptr, path, MAX_PATH);
		UStr exe = {};
		const WCHAR* pszName = wcsrchr(path, L'\\');
		wcscpy_s(exe, pszName ? pszName + 1 : path);

		int rc = call(0x0150E828); // Initialize
		void* hSession = nullptr;
		if (rc || (rc = call(0x0694D52E, &hSession)) != 0) { // DRS_CreateSession
			return rc;
		}

		void* hProfile = nullptr;
		const auto work = [&]() -> int {
			int r = call(0x375DBD6B, hSession); // DRS_LoadSettings
			if (r) {
				return r;
			}
			auto app = std::make_unique<App>();
			version(*app);
			const int found = call(0xEEE566B2, hSession, (wchar_t*)exe, &hProfile, app.get()); // DRS_FindApplicationByName

			if (action == Action::Check) {
				if (found) {
					return found;
				}
				for (const U32 id : SettingIds) {
					auto setting = std::make_unique<Setting>();
					version(*setting);
					if ((r = call(0x73BF8338, hSession, hProfile, id, setting.get())) != 0) { // DRS_GetSetting
						return r;
					}
					if (setting->current.u != 1) {
						return 1;
					}
				}
				return 0;
			}

			auto profile = std::make_unique<Profile>();
			version(*profile);
			if (action == Action::Remove) {
				if (found) {
					return 0; // nothing there
				}
				if ((r = call(0x61CD6FD6, hSession, hProfile, profile.get())) != 0) { // DRS_GetProfileInfo
					return r;
				}
				if (!profile->predefined && !wcscmp(profile->name, ProfileName)) {
					r = call(0x17093206, hSession, hProfile); // DRS_DeleteProfile: it is ours
				} else {
					for (const U32 id : SettingIds) {
						call(0xE4A26362, hSession, hProfile, id); // DRS_DeleteProfileSetting: a profile of the user or of NVIDIA stays
					}
				}
			} else {
				if (found) {
					wcscpy_s(profile->name, ProfileName);
					profile->gpu = 1; // GeForce
					if (call(0xCC176068, hSession, profile.get(), &hProfile) // DRS_CreateProfile
							&& (r = call(0x7E4A9A0B, hSession, (wchar_t*)profile->name, &hProfile)) != 0) { // DRS_FindProfileByName
						return r;
					}
					*app = {};
					version(*app);
					wcscpy_s(app->name, exe);
					wcscpy_s(app->friendly, L"MPC-3D");
					if ((r = call(0x4347A9DE, hSession, hProfile, app.get())) != 0) { // DRS_CreateApplication
						return r;
					}
				}
				for (const U32 id : SettingIds) {
					auto setting = std::make_unique<Setting>();
					version(*setting);
					setting->id = id;
					setting->current.u = 1;
					if ((r = call(0x577DD202, hSession, hProfile, setting.get())) != 0) { // DRS_SetSetting
						return r;
					}
				}
			}
			return r ? r : call(0xFCBC7E14, hSession); // DRS_SaveSettings
		};
		rc = work();
		call(0xDAD9CFF8, hSession); // DRS_DestroySession
		return rc;
	}

	// The check in a process of its own (this program with /nv3dprofile check). 0: both settings are on.
	inline int CheckInOwnProcess()
	{
		WCHAR path[MAX_PATH] = {};
		GetModuleFileNameW(nullptr, path, MAX_PATH);
		CStringW cmd;
		cmd.Format(L"\"%s\" /nv3dprofile check", path);
		STARTUPINFOW si = { sizeof(si) };
		PROCESS_INFORMATION pi = {};
		if (!CreateProcessW(path, cmd.GetBuffer(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
			return 1;
		}
		DWORD rc = 1;
		if (WaitForSingleObject(pi.hProcess, 5000) != WAIT_OBJECT_0 || !GetExitCodeProcess(pi.hProcess, &rc)) {
			rc = 1;
		}
		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
		return (int)rc;
	}

	// 3D in a borderless window over the whole screen. Without the two settings the driver shows both pictures side by side there:
	// exclusive fullscreen then, which needs no settings. The environment variable MPC3D_NV_EXCLUSIVE forces it. Read once,
	// but the user can choose exclusive while the player runs.
	inline std::atomic<bool> g_bForceExclusive = false; // the user chose exclusive, see CWinStereoPresenter::SetExclusive()

	// Are the two settings there? Asked once (it takes about 0.1 s); bAgain: they were just added.
	inline bool SettingsOn(bool bAgain = false)
	{
		static std::atomic<int> s_nOn = -1;
		if (bAgain || s_nOn < 0) {
			// MPC3D_NV_CHECK_INPROC: test only, asks the driver in this process, before the 3D device exists
			const bool bInProcess = GetEnvironmentVariableW(L"MPC3D_NV_CHECK_INPROC", nullptr, 0) != 0;
			const ULONGLONG start = GetTickCount64();
			const int rc = bInProcess ? Run(Action::Check) : CheckInOwnProcess();
			DLog(L"NV3DProfile::SettingsOn() : the driver settings for 3D in a window are %s (%d), asked in %s, %llu ms", rc ? L"missing" : L"on", rc, bInProcess ? L"this process" : L"a process of its own", GetTickCount64() - start);
			s_nOn = rc == 0;
		}
		return s_nOn == 1;
	}

	inline bool UseBorderless()
	{
		static const bool bTestExclusive = GetEnvironmentVariableW(L"MPC3D_NV_EXCLUSIVE", nullptr, 0) != 0;
		return !g_bForceExclusive && !bTestExclusive && SettingsOn();
	}

	// "/nv3dprofile add" as administrator, Windows asks the user. 0: done, ERROR_CANCELLED: the user said no, otherwise an error.
	inline int AddAsAdministrator(HWND hWnd)
	{
		WCHAR path[MAX_PATH] = {};
		GetModuleFileNameW(nullptr, path, MAX_PATH);
		SHELLEXECUTEINFOW sei = { sizeof(sei) };
		sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
		sei.hwnd = hWnd;
		sei.lpVerb = L"runas";
		sei.lpFile = path;
		sei.lpParameters = L"/nv3dprofile add";
		sei.nShow = SW_HIDE;
		if (!ShellExecuteExW(&sei) || !sei.hProcess) {
			const DWORD err = GetLastError();
			return err ? (int)err : 1;
		}
		DWORD rc = 1;
		if (WaitForSingleObject(sei.hProcess, 10000) != WAIT_OBJECT_0 || !GetExitCodeProcess(sei.hProcess, &rc)) {
			rc = 1;
		}
		CloseHandle(sei.hProcess);
		return (int)rc;
	}
}
