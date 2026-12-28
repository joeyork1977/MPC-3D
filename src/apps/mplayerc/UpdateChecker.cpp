/*
 * (C) 2013-2026 see Authors.txt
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
#include <afxinet.h>
#include "DSUtil/SysVersion.h"
#include "DSUtil/text.h"
#include "DSUtil/HTTPAsync.h"
#include "rapidjsonHelper.h"
#include "UpdateChecker.h"
#include "MainFrm.h"

#include "Version.h"

// UpdateChecker

bool UpdateChecker::IsTimeToAutoUpdate(int delay, time_t lastcheck)
{
	return (time(nullptr) >= lastcheck + delay * 24 * 3600);
}

void UpdateChecker::CheckForUpdate(bool autocheck, bool bFile)
{
	if (!bUpdating.exchange(true)) {
		AfxBeginThread(RunCheckForUpdateThread, (LPVOID)(INT_PTR)((autocheck ? 1 : 0) | (bFile ? 2 : 0)));
	}
}

// The newest version among the releases on GitHub. Not "releases/latest": that leaves out the betas.
void UpdateChecker::CheckNewVersion(UpdateResult& result)
{
	result.status = UPDATER_ERROR_CONNECT;
	CHTTPAsync HTTPAsync;
	if (FAILED(HTTPAsync.Connect(L"https://api.github.com/repos/joeyork1977/MPC-3D/releases?per_page=10", http::connectTimeout))) {
		return;
	}
	constexpr auto sizeRead = 16 * KILOBYTE;
	CStringA data;
	DWORD dwSizeRead = 0;
	int dataSize = 0;
	while (S_OK == HTTPAsync.Read(reinterpret_cast<PBYTE>(data.GetBuffer(dataSize + sizeRead) + dataSize), sizeRead, dwSizeRead, http::readTimeout)) {
		data.ReleaseBuffer(dataSize + dwSizeRead);
		dataSize = data.GetLength();
		dwSizeRead = 0;
	}
	data.ReleaseBuffer(dataSize);
	if (data.IsEmpty()) {
		return;
	}

	result.status = UPDATER_ERROR_DATA;
	rapidjson::Document json;
	if (json.Parse(data.GetString()).HasParseError() || !json.IsArray()) {
		return;
	}

	unsigned newest[3] = { MPC_VERSION_MAJOR, MPC_VERSION_MINOR, MPC_VERSION_PATCH };
#if defined(_DEBUG_LOGFILE)
	WCHAR test[32] = {}; // test only: be an older version
	if (GetEnvironmentVariableW(L"MPC3D_TEST_VERSION", test, (DWORD)std::size(test))) {
		swscanf_s(test, L"%u.%u.%u", &newest[0], &newest[1], &newest[2]);
	}
#endif
	for (const auto& release : json.GetArray()) {
		CStringW tag, url;
		unsigned v[3] = {};
		if (!release.IsObject() || !getJsonValue(release, "tag_name", tag) || !getJsonValue(release, "html_url", url)
				|| swscanf_s(tag, L"%u.%u.%u", &v[0], &v[1], &v[2]) != 3) {
			continue;
		}
		if (result.status == UPDATER_ERROR_DATA) {
			result.status = UPDATER_NO_NEW_VERSION;
		}
#if MPC3D_VERSION_BETA == 0
		bool bPrerelease = false;
		if (getJsonValue(release, "prerelease", bPrerelease) && bPrerelease) {
			continue; // betas are only offered to betas
		}
#endif
		if (std::lexicographical_compare(newest, newest + 3, v, v + 3) && StartsWith(url, L"https://github.com/joeyork1977/MPC-3D/")) {
			std::copy(v, v + 3, newest);
			result.status = UPDATER_NEW_VERSION_IS_AVAILABLE;
			result.version.Format(L"%u.%u.%u", v[0], v[1], v[2]);
			result.url = url;
		}
	}
}

UINT UpdateChecker::RunCheckForUpdateThread(LPVOID pParam)
{
	if ((INT_PTR)pParam & 2) {
		Sleep(10000);
	}
	auto pResult = std::make_unique<UpdateResult>();
	pResult->bAuto = ((INT_PTR)pParam & 1) != 0;
	CheckNewVersion(*pResult);
	DLog(L"UpdateChecker : status %d, version '%s', automatic %d", pResult->status, pResult->version.GetString(), pResult->bAuto);

	const CWnd* pMain = AfxGetApp()->m_pMainWnd;
	if (pMain && ::PostMessageW(pMain->m_hWnd, WM_RUN_ON_UI, (WPARAM)+[](LPARAM lParam) {
				const std::unique_ptr<UpdateResult> pResult((UpdateResult*)lParam);
				AfxGetMainFrame()->OnUpdateChecked(*pResult);
			}, (LPARAM)pResult.get())) {
		pResult.release();
	}
	bUpdating = false;
	return 0;
}
