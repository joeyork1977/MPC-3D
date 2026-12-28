/*
 * (C) 2003-2006 Gabest
 * (C) 2006-2026 see Authors.txt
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
#include "DX9AllocatorPresenter.h"
#include <utility>
#include <clsids.h>
#include "SubPic/DX9SubPic.h"
#include "SubPic/SubPicQueueImpl.h"
#include "IPinHook.h"
#include "DSUtil/SysVersion.h"
#include "DSUtil/D3D9Helper.h"
#include "DSUtil/DXVAState.h"
#include "DSUtil/NV3DProfile.h"
#include "IDirectVobSub.h"
#include "FocusThread.h"
#include "D3DHook.h"
#include "Variables.h"
#include "Utils.h"
#include "apps/mplayerc/mpc_messages.h"

#define FRAMERATE_MAX_DELTA 3000

using namespace DSObjects;

static const LPCSTR s_nominalrange[8] = { nullptr, "0-255", "16-235", "48-208", nullptr, nullptr, nullptr, nullptr };
static const LPCSTR s_transfermatrix[8] = { nullptr, "BT.709", "BT.601", "SMPTE 240M", "BT.2020", nullptr, nullptr, "YCgCo" };
static const LPCSTR s_transferfunction[32] = {nullptr, "Linear RGB", "1.8 gamma", "2.0 gamma", "2.2 gamma", "BT.709", "SMPTE 240M", "sRGB",
	"2.8 gamma", "Log100", "Log316", "Symmetric BT.709", "Constant luminance BT.2020", "Non-constant luminance BT.2020",
	"2.6 gamma", "SMPTE ST 2084 (PQ)", "ARIB STD-B67 (HLG)"};

static const wchar_t g_szClassName[] = L"MPCVRWindow";

// see NV3DKeepDeviceOnRelease() in AllocatorCommon.h
namespace {
	// Everything that has to stay alive together to hand a plain fullscreen 3D device from one renderer to the next.
	struct KeptNV3DDevice {
		CComPtr<IDirect3D9>       pD3D;
		CComPtr<IDirect3DDevice9> pDevice;
		CFocusThread*             pFocusThread = nullptr;
		UINT                      adapter = UINT_MAX;
		HWND                      hWnd = nullptr;
		HMODULE                   hD3D9 = nullptr; // keeps d3d9.dll loaded while the device waits
	};
	// g_bKeepNV3DDevice is set by the player before it closes the graph; the destructor of the renderer released next
	// consumes it (and clears it), so only one renderer ever parks a device.
	CCritSec       g_KeptNV3DLock;
	KeptNV3DDevice g_KeptNV3D;
	bool           g_bKeepNV3DDevice = false;

	// Ends the thread that owns the focus window of an exclusive fullscreen device.
	void QuitFocusThread(CFocusThread* pFocusThread)
	{
		if (pFocusThread) {
			pFocusThread->PostThreadMessageW(WM_QUIT, 0, 0);
			if (WaitForSingleObject(pFocusThread->m_hThread, 10000) == WAIT_TIMEOUT) {
				ASSERT(FALSE);
				TerminateThread(pFocusThread->m_hThread, 0xDEAD);
			}
		}
	}
}

// MPC-3D: NVIDIA 3D in a borderless window over the whole screen instead of exclusive fullscreen (the driver can do 3D in windows:
// NvAPI_Stereo_IsWindowedModeSupported), if the installer added the driver settings for it.
static bool NV3DBorderless()
{
	return NV3DProfile::UseBorderless();
}

#ifdef DEBUG_OR_LOG
// NVIDIA 3D: every 10 s, how evenly the pictures are sent
static void NV3DLogPace(const double dPresentMs)
{
	static LONGLONG llStart = 0, llLast = 0;
	static unsigned nSent = 0, nGaps[7] = {};
	static double dLongest = 0;

	const LONGLONG llNow = GetPerfCounter();
	if (!llStart || llNow - llLast > 5000000) { // the first picture, or the first one after a pause
		llStart = llLast = llNow;
		nSent = 0;
		ZeroMemory(nGaps, sizeof(nGaps));
		dLongest = 0;
		return;
	}
	nSent++;
	nGaps[std::clamp((int)((llNow - llLast) / 208541.7 + 0.5), 0, 6)]++; // refreshes, 47.952 a second in 3D
	llLast = llNow;
	dLongest = std::max(dLongest, dPresentMs);
	if (llNow - llStart >= 100000000) {
		DLog(L"NV3D pace: %.3f pictures/s, refreshes per picture 0:%u 1:%u 2:%u 3:%u 4:%u 5:%u 6+:%u, longest Present() %.1f ms",
			 nSent * 10000000.0 / (llNow - llStart), nGaps[0], nGaps[1], nGaps[2], nGaps[3], nGaps[4], nGaps[5], nGaps[6], dLongest);
		llStart = llNow;
		nSent = 0;
		ZeroMemory(nGaps, sizeof(nGaps));
		dLongest = 0;
	}
}
#endif

// bMono: surfaces made from now on exist once, not once per eye. For our own surfaces that hold the picture of one eye.
static void NV3DSurfaceMode(IDirect3DDevice9* pDevice, bool bMono)
{
#ifdef _WIN64
	const HMODULE hNvApi = GetModuleHandleW(L"nvapi64.dll");
#else
	const HMODULE hNvApi = GetModuleHandleW(L"nvapi.dll");
#endif
	auto pfnQI      = hNvApi ? (void*(__cdecl*)(UINT))GetProcAddress(hNvApi, "nvapi_QueryInterface") : nullptr;
	auto pfnCreate  = pfnQI ? (int(__cdecl*)(IUnknown*, void**))pfnQI(0xAC7E37F4) : nullptr;
	auto pfnDestroy = pfnQI ? (int(__cdecl*)(void*))pfnQI(0x3A153134) : nullptr;
	auto pfnMode    = pfnQI ? (int(__cdecl*)(void*, int))pfnQI(0xF5DCFCBA) : nullptr;
	void* hStereo = nullptr;
	int rc = -1;
	if (pfnCreate && pfnDestroy && pfnMode && pfnCreate(pDevice, &hStereo) == 0 && hStereo) {
		rc = pfnMode(hStereo, bMono ? 2 : 0); // NVAPI_STEREO_SURFACECREATEMODE_FORCEMONO, _AUTO
		pfnDestroy(hStereo);
	}
	DLog(L"NV3DSurfaceMode() : %s: %d", bMono ? L"mono" : L"automatic", rc);
}

// Asks NVAPI for the 3D state of the device. iSwitch: 1 switches 3D on for it first, -1 off, 0 only asks. Returns true if 3D is on.
static bool NV3DLogState(IDirect3DDevice9* pDevice, int iSwitch, LPCWSTR pszWhen)
{
	typedef void* (__cdecl* PFN_QI)(UINT);
	static PFN_QI pfnQI = nullptr;
	static bool bInit = false;
	if (!bInit) {
		bInit = true;
#ifdef _WIN64
		if (HMODULE hNvApi = LoadLibraryW(L"nvapi64.dll")) {
#else
		if (HMODULE hNvApi = LoadLibraryW(L"nvapi.dll")) {
#endif
			pfnQI = (PFN_QI)GetProcAddress(hNvApi, "nvapi_QueryInterface");
			auto pfnInit = pfnQI ? (int(__cdecl*)())pfnQI(0x0150E828) : nullptr;
			if (!pfnInit || pfnInit() != 0) {
				pfnQI = nullptr;
			}
		}
	}
	if (!pfnQI || !pDevice) {
		DLog(L"NV3DLogState() : no NVAPI");
		return false;
	}
	auto pfnCreate    = (int(__cdecl*)(IUnknown*, void**))pfnQI(0xAC7E37F4);
	auto pfnDestroy   = (int(__cdecl*)(void*))pfnQI(0x3A153134);
	auto pfnActivate  = (int(__cdecl*)(void*))pfnQI(0xF6A1AD68);
	auto pfnDeactivate = (int(__cdecl*)(void*))pfnQI(0x2D68DE96);
	auto pfnActivated = (int(__cdecl*)(void*, BYTE*))pfnQI(0x1FB0BC30);
	if (!pfnCreate || !pfnDestroy || !pfnActivate || !pfnDeactivate || !pfnActivated) {
		return false;
	}
	void* hStereo = nullptr;
	const int rcCreate = pfnCreate(pDevice, &hStereo);
	int rcActivate = 0;
	int rcOn = 0;
	BYTE bOn = 0;
	if (rcCreate == 0 && hStereo) {
		if (iSwitch) {
			rcActivate = iSwitch > 0 ? pfnActivate(hStereo) : pfnDeactivate(hStereo);
		}
		rcOn = pfnActivated(hStereo, &bOn);
		pfnDestroy(hStereo);
	}
	DLog(L"NV3DLogState() : %s: handle %d, switch %d: %d, is activated %d (%d)", pszWhen, rcCreate, iSwitch, rcActivate, bOn, rcOn);
	return bOn != 0;
}

static std::atomic<int> g_iNV3DState = 0;

int NV3DGetState()
{
	return g_iNV3DState;
}

void NV3DKeepDeviceOnRelease(bool bKeep)
{
	CAutoLock lock(&g_KeptNV3DLock);
	g_bKeepNV3DDevice = bKeep;
}

// Frees a parked device nobody took over (the next renderer was not created, or does not use it).
void NV3DReleaseKeptDevice()
{
	KeptNV3DDevice kept;
	{
		CAutoLock lock(&g_KeptNV3DLock);
		kept = std::move(g_KeptNV3D);
		g_KeptNV3D = KeptNV3DDevice();
	}
	if (kept.pDevice) {
		DLog(L"NV3DReleaseKeptDevice() : the kept 3D device was not taken over, releasing it");
		kept.pDevice.Release();
		kept.pD3D.Release();
		QuitFocusThread(kept.pFocusThread);
	}
	if (kept.hD3D9) {
		FreeLibrary(kept.hD3D9);
	}
}


// CDX9AllocatorPresenter

CDX9AllocatorPresenter::CDX9AllocatorPresenter(HWND hWnd, bool bFullscreen, HRESULT& hr, CString &_Error)
	: CDX9RenderingEngine(hWnd, hr, &_Error)
	, m_bIsFullscreen(bFullscreen)
{
	DLog(L"CDX9AllocatorPresenter::CDX9AllocatorPresenter()");

	if (FAILED(hr)) {
		_Error += L"IAllocatorPresenterImpl failed\n";
		return;
	}

	HINSTANCE hDll = D3D9Helper::GetD3X9Dll();
	if (hDll) {
		(FARPROC&)m_pfD3DXCreateLine = GetProcAddress(hDll, "D3DXCreateLine");
	}

	m_hD3D9 = LoadLibraryW(L"d3d9.dll");
	if (m_hD3D9) {
		(FARPROC&)m_pfDirect3DCreate9Ex = GetProcAddress(m_hD3D9, "Direct3DCreate9Ex");
		(FARPROC&)m_pfDirect3DCreate9   = GetProcAddress(m_hD3D9, "Direct3DCreate9");
	}

	// the stereo settings are not known yet, so start with 9Ex; CreateDevice() switches to plain D3D9 when needed
	if (FAILED(CreateD3D9Interfaces(false, m_pD3D9, m_pD3D9Ex))) {
		hr = E_FAIL;
		_Error += L"Failed to create Direct3D 9Ex\n";
		return;
	}
}

// Creates either an IDirect3D9Ex (Direct3DCreate9Ex) or a plain IDirect3D9 (Direct3DCreate9, pD3DEx is left null).
// The NVIDIA 3D Vision driver honours the NV3D stereo signature only on a plain device.
HRESULT CDX9AllocatorPresenter::CreateD3D9Interfaces(bool bPlain, CComPtr<IDirect3D9>& pD3D, CComPtr<IDirect3D9Ex>& pD3DEx)
{
	CComPtr<IDirect3D9>   pNewD3D;
	CComPtr<IDirect3D9Ex> pNewD3DEx;

	if (bPlain) {
		if (m_pfDirect3DCreate9) {
			pNewD3D.Attach(m_pfDirect3DCreate9(D3D_SDK_VERSION));
			if (!pNewD3D) {
				pNewD3D.Attach(m_pfDirect3DCreate9(D3D9b_SDK_VERSION));
			}
		}
	} else if (m_pfDirect3DCreate9Ex) {
		m_pfDirect3DCreate9Ex(D3D_SDK_VERSION, &pNewD3DEx);
		if (!pNewD3DEx) {
			m_pfDirect3DCreate9Ex(D3D9b_SDK_VERSION, &pNewD3DEx);
		}
		pNewD3D = pNewD3DEx;
	}

	if (!pNewD3D) {
		return E_FAIL;
	}

	pD3D   = pNewD3D;
	pD3DEx = pNewD3DEx;

	return S_OK;
}

CDX9AllocatorPresenter::~CDX9AllocatorPresenter()
{
	DLog(L"CDX9AllocatorPresenter::~CDX9AllocatorPresenter()");

	if (SysVersion::IsWin8orLater()) {
		D3DHook::UnHook();
	}

	DwmEnableMMCSS(FALSE);

	m_Font3D.InvalidateDeviceObjects();
	m_pLine.Release();
	m_pAlphaBitmapTexture.Release();
	m_pPointerTexture.Release();
	m_pOverlayTexture.Release();
	WinStereoReleaseSurfaces();
	m_WinStereo.Destroy(); // leaves the stereo display mode
	CleanupRenderingEngine();

	{
		CAutoLock lock(&g_KeptNV3DLock);
		// Park the plain fullscreen 3D device instead of releasing it, so the next section of a disc can take it over in CreateDevice():
		// the display mode and the 3D Vision driver then never see a device change. Only for the plain NV3D device.
		if (g_bKeepNV3DDevice && IsPlainD3D9Mode() && m_pDevice9 && m_bNV3DDevice && m_FocusThread) {
			g_bKeepNV3DDevice = false;
			// unbind everything, so the resources of this renderer are really freed with it
			CComPtr<IDirect3DSurface9> pBackBuffer;
			if (SUCCEEDED(m_pDevice9->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pBackBuffer))) {
				m_pDevice9->SetRenderTarget(0, pBackBuffer);
			}
			for (DWORD i = 1; i < 4; i++) {
				m_pDevice9->SetRenderTarget(i, nullptr);
			}
			for (DWORD i = 0; i < 8; i++) {
				m_pDevice9->SetTexture(i, nullptr);
			}
			m_pDevice9->SetPixelShader(nullptr);
			m_pDevice9->SetVertexShader(nullptr);
			m_pDevice9->SetStreamSource(0, nullptr, 0, 0);
			m_pDevice9->SetIndices(nullptr);
			m_pDevice9->SetDepthStencilSurface(nullptr);

			if (g_KeptNV3D.pDevice) { // should not happen: one is enough
				g_KeptNV3D.pDevice.Release();
				g_KeptNV3D.pD3D.Release();
				QuitFocusThread(g_KeptNV3D.pFocusThread);
				if (g_KeptNV3D.hD3D9) {
					FreeLibrary(g_KeptNV3D.hD3D9);
				}
				g_KeptNV3D = KeptNV3DDevice();
			}
			g_KeptNV3D.pD3D         = m_pD3D9;
			g_KeptNV3D.pDevice      = m_pDevice9;
			g_KeptNV3D.pFocusThread = m_FocusThread;
			g_KeptNV3D.adapter      = m_CurrentAdapter;
			g_KeptNV3D.hWnd         = m_hWnd;
			g_KeptNV3D.hD3D9        = LoadLibraryW(L"d3d9.dll");
			m_FocusThread = nullptr; // it belongs to the kept device now

			m_pDevice9.p->AddRef();
			const ULONG refs = m_pDevice9.p->Release();
			DLog(L"CDX9AllocatorPresenter::~CDX9AllocatorPresenter() : 3D device kept for the next renderer (refcount %u)", refs);
		}
	}

	m_pDevice9Refresh.Release();
	m_pDevice9.Release();
	m_pDevice9Ex.Release();
	m_pD3D9.Release();
	m_pD3D9Ex.Release();

	if (m_hD3D9) {
		FreeLibrary(m_hD3D9);
		m_hD3D9 = nullptr;
	}

	if (m_FocusThread) {
		m_FocusThread->PostThreadMessageW(WM_QUIT, 0, 0);
		if (WaitForSingleObject(m_FocusThread->m_hThread, 10000) == WAIT_TIMEOUT) {
			ASSERT(FALSE);
			TerminateThread(m_FocusThread->m_hThread, 0xDEAD);
		}
	}

	BOOL ret;

	if (m_hWndVR) {
		ret = DestroyWindow(m_hWndVR);
		DLogIf(ret == 0, L"DestroyWindow failed (%s)!", HR2Str(HRESULT_FROM_WIN32(GetLastError())));
	}

	ret = UnregisterClassW(g_szClassName, AfxGetApp()->m_hInstance);
	DLog(L"Unregistering '%s' class %s.", g_szClassName, ret ? L"completed successfully" : L"failed");
}

HRESULT CDX9AllocatorPresenter::RegisterWindowClass()
{
	WNDCLASSEXW wc = {};
	wc.cbSize = sizeof(wc);
	wc.lpfnWndProc = ::DefWindowProcW;
	wc.hInstance = AfxGetApp()->m_hInstance;
	wc.lpszClassName = g_szClassName;

	if (!RegisterClassExW(&wc)) {
		DWORD dwError = GetLastError();
		HRESULT hr = HRESULT_FROM_WIN32(dwError);
		DLog(L"Registering '%s' class failed (%s)!", g_szClassName, HR2Str(hr));
		return hr;
	}

	DLog(L"Registering '%s' class completed successfully.", g_szClassName);
	return S_OK;
}

#if 0
class CRandom31
{
public:

	CRandom31() {
		m_Seed = 12164;
	}

	void f_SetSeed(int32_t _Seed) {
		m_Seed = _Seed;
	}
	int32_t f_GetSeed() {
		return m_Seed;
	}
	/*
	Park and Miller's psuedo-random number generator.
	*/
	int32_t m_Seed;
	int32_t f_Get() {
		static const int32_t A = 16807;
		static const int32_t M = 2147483647; // 2^31 - 1
		static const int32_t q = M / A;      // M / A
		static const int32_t r = M % A;      // M % A
		m_Seed = A * (m_Seed % q) - r * (m_Seed / q);
		if (m_Seed < 0) {
			m_Seed += M;
		}
		return m_Seed;
	}

	static int32_t fs_Max() {
		return 2147483646;
	}

	double f_GetFloat() {
		return double(f_Get()) * (1.0 / double(fs_Max()));
	}
};

class CVSyncEstimation
{
private:
	class CHistoryEntry
	{
	public:
		CHistoryEntry() {
			m_Time = 0;
			m_ScanLine = -1;
		}
		LONGLONG m_Time;
		int m_ScanLine;
	};

	class CSolution
	{
	public:
		CSolution() {
			m_ScanLines = 1000;
			m_ScanLinesPerSecond = m_ScanLines * 100;
		}
		int m_ScanLines;
		double m_ScanLinesPerSecond;
		double m_SqrSum;

		void f_Mutate(double _Amount, CRandom31 &_Random, int _MinScans) {
			int ToDo = _Random.f_Get() % 10;
			if (ToDo == 0) {
				m_ScanLines = m_ScanLines / 2;
			} else if (ToDo == 1) {
				m_ScanLines = m_ScanLines * 2;
			}

			m_ScanLines = m_ScanLines * (1.0 + (_Random.f_GetFloat() * _Amount) - _Amount * 0.5);
			m_ScanLines = std::max(m_ScanLines, _MinScans);

			if (ToDo == 2) {
				m_ScanLinesPerSecond /= (_Random.f_Get() % 4) + 1;
			} else if (ToDo == 3) {
				m_ScanLinesPerSecond *= (_Random.f_Get() % 4) + 1;
			}

			m_ScanLinesPerSecond *= 1.0 + (_Random.f_GetFloat() * _Amount) - _Amount * 0.5;
		}

		void f_SpawnInto(CSolution &_Other, CRandom31 &_Random, int _MinScans) {
			_Other = *this;
			_Other.f_Mutate(_Random.f_GetFloat() * 0.1, _Random, _MinScans);
		}

		static int fs_Compare(const void *_pFirst, const void *_pSecond) {
			const CSolution *pFirst = (const CSolution *)_pFirst;
			const CSolution *pSecond = (const CSolution *)_pSecond;
			if (pFirst->m_SqrSum < pSecond->m_SqrSum) {
				return -1;
			} else if (pFirst->m_SqrSum > pSecond->m_SqrSum) {
				return 1;
			}
			return 0;
		}
	};

	const static int NumHistory = 128;

	CHistoryEntry m_History[NumHistory];
	int m_iHistory;
	CSolution m_OldSolutions[2];

	CRandom31 m_Random;

	double fp_GetSquareSum(double _ScansPerSecond, double _ScanLines) {
		double SquareSum = 0;
		int nHistory = std::min(m_nHistory, NumHistory);
		int iHistory = m_iHistory - nHistory;
		if (iHistory < 0) {
			iHistory += NumHistory;
		}
		for (int i = 1; i < nHistory; ++i) {
			int iHistory0 = iHistory + i - 1;
			int iHistory1 = iHistory + i;
			if (iHistory0 < 0) {
				iHistory0 += NumHistory;
			}
			iHistory0 = iHistory0 % NumHistory;
			iHistory1 = iHistory1 % NumHistory;
			ASSERT(m_History[iHistory0].m_Time != 0);
			ASSERT(m_History[iHistory1].m_Time != 0);

			double DeltaTime = (m_History[iHistory1].m_Time - m_History[iHistory0].m_Time)/10000000.0;
			double PredictedScanLine = m_History[iHistory0].m_ScanLine + DeltaTime * _ScansPerSecond;
			PredictedScanLine = fmod(PredictedScanLine, _ScanLines);
			double Delta = (m_History[iHistory1].m_ScanLine - PredictedScanLine);
			double DeltaSqr = Delta * Delta;
			SquareSum += DeltaSqr;
		}
		return SquareSum;
	}

	int m_nHistory;
public:

	CVSyncEstimation() {
		m_iHistory = 0;
		m_nHistory = 0;
	}

	void f_AddSample(int _ScanLine, LONGLONG _Time) {
		m_History[m_iHistory].m_ScanLine = _ScanLine;
		m_History[m_iHistory].m_Time = _Time;
		++m_nHistory;
		m_iHistory = (m_iHistory + 1) % NumHistory;
	}

	void f_GetEstimation(double &_RefreshRate, int &_ScanLines, int _ScreenSizeY, int _WindowsRefreshRate) {
		_RefreshRate = 0;
		_ScanLines = 0;

		int iHistory = m_iHistory;
		// We have a full history
		if (m_nHistory > 10) {
			for (int l = 0; l < 5; ++l) {
				const int nSol = 3+5+5+3;
				CSolution Solutions[nSol];

				Solutions[0] = m_OldSolutions[0];
				Solutions[1] = m_OldSolutions[1];
				Solutions[2].m_ScanLines = _ScreenSizeY;
				Solutions[2].m_ScanLinesPerSecond = _ScreenSizeY * _WindowsRefreshRate;

				int iStart = 3;
				for (int i = iStart; i < iStart + 5; ++i) {
					Solutions[0].f_SpawnInto(Solutions[i], m_Random, _ScreenSizeY);
				}
				iStart += 5;
				for (int i = iStart; i < iStart + 5; ++i) {
					Solutions[1].f_SpawnInto(Solutions[i], m_Random, _ScreenSizeY);
				}
				iStart += 5;
				for (int i = iStart; i < iStart + 3; ++i) {
					Solutions[2].f_SpawnInto(Solutions[i], m_Random, _ScreenSizeY);
				}

				int Start = 2;
				if (l == 0) {
					Start = 0;
				}
				for (int i = Start; i < nSol; ++i) {
					Solutions[i].m_SqrSum = fp_GetSquareSum(Solutions[i].m_ScanLinesPerSecond, Solutions[i].m_ScanLines);
				}

				qsort(Solutions, nSol, sizeof(Solutions[0]), &CSolution::fs_Compare);
				for (int i = 0; i < 2; ++i) {
					m_OldSolutions[i] = Solutions[i];
				}
			}

			_ScanLines = m_OldSolutions[0].m_ScanLines + 0.5;
			_RefreshRate = 1.0 / (m_OldSolutions[0].m_ScanLines / m_OldSolutions[0].m_ScanLinesPerSecond);
		} else {
			m_OldSolutions[0].m_ScanLines = _ScreenSizeY;
			m_OldSolutions[1].m_ScanLines = _ScreenSizeY;
		}
	}
};
#endif

HANDLE CDX9AllocatorPresenter::LockD3DDevice()
{
	if (m_pDevice9Ex) {
		_RTL_CRITICAL_SECTION *pCritSec = (_RTL_CRITICAL_SECTION *)((size_t)m_pDevice9Ex.p + sizeof(size_t));

		if (!IsBadReadPtr(pCritSec, sizeof(*pCritSec)) && !IsBadWritePtr(pCritSec, sizeof(*pCritSec))
			&& !IsBadReadPtr(pCritSec->DebugInfo, sizeof(*(pCritSec->DebugInfo))) && !IsBadWritePtr(pCritSec->DebugInfo, sizeof(*(pCritSec->DebugInfo)))) {
			if (pCritSec->DebugInfo->CriticalSection == pCritSec) {
				EnterCriticalSection(pCritSec);
				return pCritSec->OwningThread;
			}
		}
	}
	return nullptr;
}

void CDX9AllocatorPresenter::UnlockD3DDevice(HANDLE& lockOwner)
{
	if (m_pDevice9Ex) {
		_RTL_CRITICAL_SECTION *pCritSec = (_RTL_CRITICAL_SECTION *)((size_t)m_pDevice9Ex.p + sizeof(size_t));

		if (!IsBadReadPtr(pCritSec, sizeof(*pCritSec)) && !IsBadWritePtr(pCritSec, sizeof(*pCritSec))
			&& !IsBadReadPtr(pCritSec->DebugInfo, sizeof(*(pCritSec->DebugInfo))) && !IsBadWritePtr(pCritSec->DebugInfo, sizeof(*(pCritSec->DebugInfo)))) {
			if (pCritSec->DebugInfo->CriticalSection == pCritSec && pCritSec->OwningThread == lockOwner) {
				LeaveCriticalSection(pCritSec);
			}
		}
	}
}

// Ex-only calls with fallbacks for a plain IDirect3DDevice9 / IDirect3D9 (pDevEx / pD3DEx can be null)
static HRESULT GetAdapterDisplayModeCompat(IDirect3D9* pD3D, IDirect3D9Ex* pD3DEx, UINT adapter, D3DDISPLAYMODEEX* pModeEx)
{
	if (pD3DEx) {
		return pD3DEx->GetAdapterDisplayModeEx(adapter, pModeEx, nullptr);
	}

	D3DDISPLAYMODE mode = {};
	HRESULT hr = pD3D->GetAdapterDisplayMode(adapter, &mode);
	if (SUCCEEDED(hr)) {
		pModeEx->Size = sizeof(*pModeEx);
		pModeEx->Width = mode.Width;
		pModeEx->Height = mode.Height;
		pModeEx->RefreshRate = mode.RefreshRate;
		pModeEx->Format = mode.Format;
		pModeEx->ScanLineOrdering = D3DSCANLINEORDERING_PROGRESSIVE;
	}
	return hr;
}

static HRESULT ResetDeviceCompat(IDirect3DDevice9* pDev, IDirect3DDevice9Ex* pDevEx, D3DPRESENT_PARAMETERS* pPP, D3DDISPLAYMODEEX* pModeEx)
{
	return pDevEx ? pDevEx->ResetEx(pPP, pPP->Windowed ? nullptr : pModeEx) : pDev->Reset(pPP);
}

static HRESULT CheckDeviceStateCompat(IDirect3DDevice9* pDev, IDirect3DDevice9Ex* pDevEx, HWND hWnd)
{
	return pDevEx ? pDevEx->CheckDeviceState(hWnd) : pDev->TestCooperativeLevel();
}

static void GetMaxResolution(IDirect3D9* pD3D, CSize& size)
{
	UINT cx = 0;
	UINT cy = 0;
	for (UINT adp = 0, num_adp = pD3D->GetAdapterCount(); adp < num_adp; ++adp) {
		D3DDISPLAYMODE d3ddm = { sizeof(d3ddm) };
		if (SUCCEEDED(pD3D->GetAdapterDisplayMode(adp, &d3ddm))) {
			cx = std::max(cx, d3ddm.Width);
			cy = std::max(cy, d3ddm.Height);
		}
	}

	size.SetSize(cx, cy);
}

HRESULT CDX9AllocatorPresenter::CreateDevice(CString &_Error)
{
	DLog(L"CDX9AllocatorPresenter::CreateDevice()");

	// extern variable
	g_nFrameType = PICT_NONE;

	CAutoLock lock(&m_RenderLock);

	ZeroMemory(m_DetectedFrameTimeHistory, sizeof(m_DetectedFrameTimeHistory));
	ZeroMemory(m_DetectedFrameTimeHistoryHistory, sizeof(m_DetectedFrameTimeHistoryHistory));

	ZeroMemory(m_ldDetectedRefreshRateList, sizeof(m_ldDetectedRefreshRateList));
	ZeroMemory(m_ldDetectedScanlineRateList, sizeof(m_ldDetectedScanlineRateList));

	ZeroMemory(m_Jitters, sizeof(m_Jitters));
	ZeroMemory(m_llSyncOffsets, sizeof(m_llSyncOffsets));

	ZeroMemory(m_TimeChangeHistory, sizeof(m_TimeChangeHistory));
	ZeroMemory(m_ClockChangeHistory, sizeof(m_ClockChangeHistory));

	m_DetectedFrameRate				= 0.0;
	m_DetectedFrameTime				= 0.0;
	m_DetectedFrameTimeStdDev		= 0.0;
	m_DetectedLock					= false;
	m_DetectedFrameTimePos			= 0;

	m_DetectedRefreshRatePos		= 0;
	m_DetectedRefreshTimePrim		= 0.0;
	m_DetectedScanlineTime			= 0.0;
	m_DetectedScanlineTimePrim		= 0.0;
	m_DetectedRefreshRate			= 0.0;

	m_nNextJitter					= 0;
	m_nNextSyncOffset				= 0;
	m_llLastPerf					= 0;
	m_fAvrFps						= 0.0;
	m_fJitterStdDev					= 0.0;
	m_fSyncOffsetStdDev				= 0.0;
	m_fSyncOffsetAvr				= 0.0;
	m_bSyncStatsAvailable			= false;

	m_VBlankEndWait					= 0;
	m_VBlankMin						= 300000;
	m_VBlankMinCalc					= 300000;
	m_VBlankMax						= 0;
	m_VBlankStartWait				= 0;
	m_VBlankWaitTime				= 0;
	m_VBlankLockTime				= 0;
	m_PresentWaitTime				= 0;
	m_PresentWaitTimeMin			= 3000000000;
	m_PresentWaitTimeMax			= 0;

	m_VBlankEndPresent				= -100000;
	m_VBlankStartMeasureTime		= 0;
	m_VBlankStartMeasure			= 0;

	m_PaintTime						= 0;
	m_PaintTimeMin					= 3000000000;
	m_PaintTimeMax					= 0;

	m_RasterStatusWaitTime			= 0;
	m_RasterStatusWaitTimeMin		= 3000000000;
	m_RasterStatusWaitTimeMax		= 0;
	m_RasterStatusWaitTimeMaxCalc	= 0;

	m_ClockDiff						= 0.0;
	m_ClockDiffPrim					= 0.0;
	m_ClockDiffCalc					= 0.0;

	m_ModeratedTimeSpeed			= 1.0;
	m_ModeratedTimeSpeedDiff		= 0.0;
	m_ModeratedTimeSpeedPrim		= 0.0;

	m_ClockTimeChangeHistoryPos		= 0;

	m_bDisplayChanged				= false;

	m_pLine.Release();

	m_bAlphaBitmapEnable = false;
	m_pAlphaBitmapTexture.Release();
	m_pPointerTexture.Release(); // D3DPOOL_DEFAULT: made again by DrawPointer()
	WinStereoReleaseSurfaces(); // D3DPOOL_DEFAULT too: made again by Paint()
	{
		// The overlay texture is a D3DPOOL_DEFAULT resource and dies with the device; DrawMenuOverlay rebuilds it from m_OverlayData.
		CAutoLock lock(&m_OverlayLock);
		m_pOverlayTexture.Release();
		m_bOverlayDirty = !m_OverlayData.empty();
	}
	ZeroMemory(&m_AlphaBitmapParams, sizeof(m_AlphaBitmapParams));

	CleanupRenderingEngine();

	if (!m_pD3D9) {
		_Error += L"Failed to create D3D9 Ex\n";
		return E_UNEXPECTED;
	}

	// STEREO3D_TopBottom_to_NV3D needs a plain Direct3DCreate9 + IDirect3D9::CreateDevice device (m_pD3D9Ex/m_pDevice9Ex stay null).
	// Switching between the plain and the 9Ex mode needs a new D3D9 object and a new device (not a Reset).
	const bool bPlainD3D9 = IsPlainD3D9Mode();

	// disc menus: take over the device of the renderer of the previous section (see NV3DKeepDeviceOnRelease)
	bool bKeptDevice = false;
	if (bPlainD3D9 && !m_pDevice9) {
		HMODULE hKeptD3D9 = nullptr;
		{
			CAutoLock lockKept(&g_KeptNV3DLock);
			if (g_KeptNV3D.pDevice && g_KeptNV3D.hWnd == m_hWnd) {
				m_pD3D9       = g_KeptNV3D.pD3D;
				m_pD3D9Ex.Release();
				m_pDevice9    = g_KeptNV3D.pDevice;
				m_pDevice9Ex.Release();
				if (NV3DBorderless()) {
					m_pD3D9->QueryInterface(IID_PPV_ARGS(&m_pD3D9Ex));
					m_pDevice9->QueryInterface(IID_PPV_ARGS(&m_pDevice9Ex));
				}
				m_bNV3DDevice = true;
				m_FocusThread = g_KeptNV3D.pFocusThread;
				m_CurrentAdapter = g_KeptNV3D.adapter;
				hKeptD3D9     = g_KeptNV3D.hD3D9;
				g_KeptNV3D    = KeptNV3DDevice();
				bKeptDevice   = true;
			}
		}
		if (hKeptD3D9) {
			FreeLibrary(hKeptD3D9); // this renderer has its own reference (m_hD3D9)
		}
		DLogIf(bKeptDevice, L"    => taking over the 3D device of the previous renderer");
	}
	// A plain device and a 9Ex device cannot be turned into each other with Reset: drop the old device and create the other
	// kind of D3D object.
	bool bD3D9ModeChanged = false;
	// The borderless NVIDIA device is a 9Ex one too, but not the one of the player's window.
	const bool bPlainObject = bPlainD3D9 && !NV3DBorderless();
	if (bPlainObject == !!m_pD3D9Ex || (m_pDevice9 && bPlainD3D9 != m_bNV3DDevice)) {
		DLog(L"    => D3D9 mode changed: NVIDIA 3D %d -> %d, plain %d -> %d", m_bNV3DDevice, bPlainD3D9, !m_pD3D9Ex, bPlainObject);

		m_pDevice9Refresh.Release();
		m_pDevice9.Release();
		m_pDevice9Ex.Release();

		HRESULT hrD3D = CreateD3D9Interfaces(bPlainObject, m_pD3D9, m_pD3D9Ex);
		if (FAILED(hrD3D)) {
			_Error += bPlainD3D9 ? L"Failed to create Direct3D 9\n" : L"Failed to create Direct3D 9Ex\n";
			return hrD3D;
		}
		bD3D9ModeChanged = true;
	}
	DLog(L"CreateDevice (%s%s)", bPlainObject ? L"plain D3D9" : L"D3D9Ex", bPlainD3D9 ? L", NV3D mode" : L"");
	m_bNV3DDevice = bPlainD3D9;
	m_bNV3DOccluded = false;

	m_AdapterCount = m_pD3D9->GetAdapterCount();

	UINT currentAdapter = GetAdapter(m_pD3D9);
	// a plain device is always re-created: Reset() would need every D3DPOOL_DEFAULT resource released first (not needed with 9Ex).
	// A device taken over from the previous renderer has none left (they went with that renderer).
	bool bTryToReset = (currentAdapter == m_CurrentAdapter) && !bD3D9ModeChanged && (!bPlainObject || bKeptDevice);

	if (m_bNeedCreateWindow || !bTryToReset) {
		m_bNeedCreateWindow = false;

		if (m_hWndVR) {
			DestroyWindow(m_hWndVR);
			m_hWndVR = nullptr;

			if (m_bIsFullscreen) {
				bTryToReset = false;
			}
		}

		if (!m_bIsFullscreen && m_ExtraSets.iPresentMode) {
			m_hWndVR = CreateWindowExW(
				0,
				g_szClassName,
				nullptr,
				WS_VISIBLE | WS_DISABLED | WS_CHILDWINDOW | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
				0, 0, 1, 1,
				m_hWnd,
				nullptr,
				AfxGetApp()->m_hInstance,
				nullptr
			);

			if (m_hWndVR && !m_windowRect.IsRectEmpty()) {
				SetWindowPos(m_hWndVR, nullptr, m_windowRect.left, m_windowRect.top, m_windowRect.Width(), m_windowRect.Height(), SWP_NOZORDER | SWP_NOACTIVATE);
			}
		}
	}

	// Windows stereo needs its (hidden) windows made on this thread, the UI thread; after the renderer's own window above, so they lie over it
	if (IsWinStereo() && !m_bPreviewMode && !bPlainD3D9) {
		m_WinStereo.Create(m_hWnd);
	} else {
		m_WinStereo.Destroy();
	}

	if (!bTryToReset) {
		if (m_pDevice9) {
			// diagnostic: other holders of the old device keep it alive (and a fullscreen device keeps exclusive mode)
			m_pDevice9.p->AddRef();
			const ULONG refs = m_pDevice9.p->Release();
			DLog(L"    => releasing old device, refcount before our release: %u (plain: %d)", refs, !m_pDevice9Ex);
		}
		m_pDevice9.Release();
		m_pDevice9Ex.Release();
		m_pDevice9Refresh.Release();
		m_CurrentAdapter = currentAdapter;

		m_GPUUsage.Init(m_D3D9DeviceName, m_D3D9Device);
	} else if (bKeptDevice) {
		m_GPUUsage.Init(m_D3D9DeviceName, m_D3D9Device);
	}

	HRESULT hr = S_OK;

	m_bCompositionEnabled = FALSE;
	DwmIsCompositionEnabled(&m_bCompositionEnabled);

	// detect FP 16-bit textures support
	m_bFP16Support = SUCCEEDED(m_pD3D9->CheckDeviceFormat(m_CurrentAdapter, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, D3DUSAGE_QUERY_FILTER, D3DRTYPE_VOLUMETEXTURE, D3DFMT_A16B16G16R16F));

	// set surface formats
	switch (m_ExtraSets.iSurfaceFormat) {
	case D3DFMT_A16B16G16R16F:
		if (m_bFP16Support) {
			m_SurfaceFmt = D3DFMT_A16B16G16R16F;
			break;
		}
		[[fallthrough]];
	case D3DFMT_A2R10G10B10: {
		bool b10bitSupport = SUCCEEDED(m_pD3D9->CheckDeviceFormat(m_CurrentAdapter, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, D3DUSAGE_QUERY_FILTER, D3DRTYPE_TEXTURE, D3DFMT_A2R10G10B10));
		if (b10bitSupport) {
			m_SurfaceFmt = D3DFMT_A2R10G10B10;
			break;
		}
		[[fallthrough]];
	}
	default:
		m_SurfaceFmt = D3DFMT_X8R8G8B8;
	}

	D3DDISPLAYMODEEX d3ddmEx = { sizeof(d3ddmEx) };
	GetAdapterDisplayModeCompat(m_pD3D9, m_pD3D9Ex, m_CurrentAdapter, &d3ddmEx);
	m_ScreenSize.SetSize(d3ddmEx.Width, d3ddmEx.Height);

	CSize backBufferSize;
	GetMaxResolution(m_pD3D9, backBufferSize);

	if (m_bIsFullscreen && SysVersion::IsWin8orLater() && !SysVersion::IsWin10v1809orLater()) {
		D3DHook::Hook(m_D3D9Device, d3ddmEx.RefreshRate);
	}

	bool b10BitOutput = m_ExtraSets.b10BitOutput && !bPlainD3D9; // the NVIDIA stereo signature needs an X8R8G8B8 back buffer

	// set the display settings from D3DDISPLAYMODEEX
	m_MonitorName.Empty();
	m_nMonitorHorRes = d3ddmEx.Width;
	m_nMonitorVerRes = d3ddmEx.Height;
	m_rcMonitor.SetRect(0, 0, d3ddmEx.Width, d3ddmEx.Height);
	m_dRefreshRate = d3ddmEx.RefreshRate;

	{ // get more accurate and expanded display parameters
		int monitorBitsPerChannel = 0;

		HMONITOR hMonitor = MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST);
		MONITORINFOEXW mi = { sizeof(mi) };
		if (GetMonitorInfoW(hMonitor, (MONITORINFO*)&mi)) {
			m_rcMonitor = mi.rcMonitor;

			DisplayConfig_t dc = {};
			if (GetDisplayConfig(mi.szDevice, dc)) {
				m_MonitorName = dc.monitorName;
				m_nMonitorHorRes = dc.width;
				m_nMonitorVerRes = dc.height;

				if (dc.refreshRate.Numerator && dc.refreshRate.Denominator) {
					m_dRefreshRate = (double)dc.refreshRate.Numerator / (double)dc.refreshRate.Denominator;
				}
				monitorBitsPerChannel = dc.bitsPerChannel;
			}
		}

		if (b10BitOutput) {
			b10BitOutput = (monitorBitsPerChannel >= 10);
		}

		DLogIf(m_MonitorName.IsEmpty(), "    => ERROR: failed to get expanded display parameters!");
	}

	ZeroMemory(&m_d3dpp, sizeof(m_d3dpp));

	if (m_bIsFullscreen) {
		if (b10BitOutput) {
			b10BitOutput = SUCCEEDED(m_pD3D9->CheckDeviceType(m_CurrentAdapter, D3DDEVTYPE_HAL, D3DFMT_A2R10G10B10, D3DFMT_A2R10G10B10, FALSE));
		}

		if (b10BitOutput) {
			m_d3dpp.BackBufferFormat = D3DFMT_A2R10G10B10;
		} else {
			m_d3dpp.BackBufferFormat = D3DFMT_X8R8G8B8;
		}
		m_d3dpp.Windowed = FALSE;
		m_d3dpp.hDeviceWindow = m_hWnd;
		m_d3dpp.SwapEffect = D3DSWAPEFFECT_FLIP;
		m_d3dpp.BackBufferCount = 3;
		m_d3dpp.Flags = D3DPRESENTFLAG_VIDEO;
		m_d3dpp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
		m_d3dpp.FullScreen_RefreshRateInHz = m_refreshRate = d3ddmEx.RefreshRate;
		m_d3dpp.BackBufferWidth = m_ScreenSize.cx;
		m_d3dpp.BackBufferHeight = m_ScreenSize.cy;

		const bool bBorderless = bPlainD3D9 && NV3DBorderless();
		if (bBorderless) {
			// the player's fullscreen window covers the monitor and the display mode is the 3D one already
			m_d3dpp.Windowed = TRUE;
			// flip model: with D3DSWAPEFFECT_DISCARD the driver took a picture for every eye, 48 a second, and showed the right one to both
			m_d3dpp.SwapEffect = D3DSWAPEFFECT_FLIPEX;
			m_d3dpp.BackBufferCount = 3;
			m_d3dpp.FullScreen_RefreshRateInHz = 0;
			if (m_refreshRate == 23) {
				// Waiting for the refresh, the driver lets only 23.0 pictures a second through in 3D, the whole number of the
				// mode's name, although the screen runs at 23.976: the picture fell behind the sound, and after a second of delay
				// (about every 26 s) playback stopped to catch up. The render thread shows each picture at its time by itself.
				m_d3dpp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
			}
			DLog(L"    => NVIDIA 3D in a borderless window: %dx%d @ %u Hz, %s", m_ScreenSize.cx, m_ScreenSize.cy, m_refreshRate,
				 m_refreshRate == 23 ? L"timed by the player" : L"timed by the driver");
		}

		// The display left the 3D mode by itself (AV receiver switched off or on): the player leaves fullscreen a moment later. Until then
		// the driver would draw its red "Current mode ... is not HDMI 3D compatible" over the two pictures, so 3D is switched off and the
		// screen stays black. A change to another 3D mode (next file with another frame rate) is not a loss.
		m_bNV3DModeLost = false;
		if (bBorderless) {
			const bool b3DMode = (m_ScreenSize.cy == 1080 && (m_refreshRate == 23 || m_refreshRate == 24))
							  || (m_ScreenSize.cy == 720 && (m_refreshRate == 50 || m_refreshRate == 59 || m_refreshRate == 60));
			if (bTryToReset && m_pDevice9 && !b3DMode && m_uNV3DModeHz && (m_szNV3DMode != m_ScreenSize || m_uNV3DModeHz != m_refreshRate)) {
				m_bNV3DModeLost = true;
				DLog(L"    => the display left the 3D mode %dx%d @ %u Hz: 3D off, black", m_szNV3DMode.cx, m_szNV3DMode.cy, m_uNV3DModeHz);
			} else {
				m_szNV3DMode = m_ScreenSize;
				m_uNV3DModeHz = m_refreshRate;
			}
		}

		if (!m_FocusThread) {
			m_FocusThread = (CFocusThread*)AfxBeginThread(RUNTIME_CLASS(CFocusThread), 0, 0, 0);
		}

		d3ddmEx.Format = m_d3dpp.BackBufferFormat;

		bTryToReset = bTryToReset && m_pDevice9;
		if (bTryToReset && bKeptDevice) {
			// same window, same display mode: keep the device exactly as it is, so neither the display nor the stereo
			// driver notice the change of section. Otherwise a Reset (still no new device).
			D3DPRESENT_PARAMETERS pp = {};
			CComPtr<IDirect3DSwapChain9> pSwapChain;
			const bool bSame = SUCCEEDED(m_pDevice9->GetSwapChain(0, &pSwapChain)) && SUCCEEDED(pSwapChain->GetPresentParameters(&pp))
				&& pp.Windowed == m_d3dpp.Windowed && pp.hDeviceWindow == m_d3dpp.hDeviceWindow
				&& pp.BackBufferWidth == m_d3dpp.BackBufferWidth && pp.BackBufferHeight == m_d3dpp.BackBufferHeight
				&& pp.BackBufferFormat == m_d3dpp.BackBufferFormat && pp.BackBufferCount == m_d3dpp.BackBufferCount
				&& (bBorderless ? pp.PresentationInterval == m_d3dpp.PresentationInterval : pp.FullScreen_RefreshRateInHz == m_d3dpp.FullScreen_RefreshRateInHz)
				&& m_pDevice9->TestCooperativeLevel() == D3D_OK;
			if (bSame) {
				hr = S_OK;
				DLog(L"    => kept 3D device: same parameters, no reset");
			} else {
				bTryToReset = SUCCEEDED(hr = ResetDeviceCompat(m_pDevice9, m_pDevice9Ex, &m_d3dpp, &d3ddmEx));
				DLog(L"    => kept 3D device: Reset : %s", S_OK == hr ? L"S_OK" : GetWindowsErrorMessage(hr, m_hD3D9).GetString());
			}
		} else if (bTryToReset) {
			bTryToReset = SUCCEEDED(hr = ResetDeviceCompat(m_pDevice9, m_pDevice9Ex, &m_d3dpp, &d3ddmEx));
			DLog(L"    => ResetEx(fullscreen) : %s", S_OK == hr ? L"S_OK" : GetWindowsErrorMessage(hr, m_hD3D9).GetString());
		}

		if (!bTryToReset) {
			m_pDevice9.Release();
			m_pDevice9Ex.Release();
			if (bBorderless && m_pD3D9Ex) {
				hr = m_pD3D9Ex->CreateDeviceEx(
						m_CurrentAdapter, D3DDEVTYPE_HAL, m_hWnd,
						GetVertexProcessing() | D3DCREATE_FPU_PRESERVE | D3DCREATE_MULTITHREADED | D3DCREATE_NOWINDOWCHANGES,
						&m_d3dpp, nullptr, &m_pDevice9Ex);
				m_pDevice9 = m_pDevice9Ex;
				DLog(L"    => CreateDeviceEx(fullscreen, borderless NVIDIA 3D, flip) : %s", S_OK == hr ? L"S_OK" : GetWindowsErrorMessage(hr, m_hD3D9).GetString());
			} else if (m_pD3D9Ex) {
				hr = m_pD3D9Ex->CreateDeviceEx(
						m_CurrentAdapter, D3DDEVTYPE_HAL, m_FocusThread->GetFocusWindow(),
						GetVertexProcessing() | D3DCREATE_FPU_PRESERVE | D3DCREATE_MULTITHREADED | D3DCREATE_ENABLE_PRESENTSTATS | D3DCREATE_NOWINDOWCHANGES, //D3DCREATE_MANAGED
						&m_d3dpp, &d3ddmEx, &m_pDevice9Ex);
				m_pDevice9 = m_pDevice9Ex;
				DLog(L"    => CreateDeviceEx(fullscreen) : %s", S_OK == hr ? L"S_OK" : GetWindowsErrorMessage(hr, m_hD3D9).GetString());
			} else {
				// plain D3D9: no PRESENTSTATS (Ex-only); the refresh rate is taken from m_d3dpp.FullScreen_RefreshRateInHz
				hr = m_pD3D9->CreateDevice(
						m_CurrentAdapter, D3DDEVTYPE_HAL, m_FocusThread->GetFocusWindow(),
						GetVertexProcessing() | D3DCREATE_FPU_PRESERVE | D3DCREATE_MULTITHREADED | D3DCREATE_NOWINDOWCHANGES,
						&m_d3dpp, &m_pDevice9);
				DLog(L"    => CreateDevice(fullscreen, plain) : %s", S_OK == hr ? L"S_OK" : GetWindowsErrorMessage(hr, m_hD3D9).GetString());
			}
		}
		static bool s_bNV3DSwitchedOff = false; // the device may go on to the next renderer
		if (bPlainD3D9 && (!bKeptDevice || s_bNV3DSwitchedOff) && SUCCEEDED(hr) && m_pDevice9) {
			NV3DLogState(m_pDevice9, m_bNV3DModeLost ? -1 : bBorderless ? 1 : 0, bTryToReset ? L"device reset" : L"new device");
			g_iNV3DState = 0;
			s_bNV3DSwitchedOff = m_bNV3DModeLost;
			m_nNV3DWaitFrames = 0;
			m_bNV3DWaitOn = false;
			m_llNV3DWaitStart = GetPerfCounter();
		}

		if (m_pDevice9) {
			m_BackbufferFmt = m_d3dpp.BackBufferFormat;
			m_DisplayFmt = d3ddmEx.Format;
		}
	} else {
		m_d3dpp.Windowed = TRUE;
		m_d3dpp.hDeviceWindow = m_hWndVR ? m_hWndVR : m_hWnd;
		if (m_ExtraSets.iPresentMode == 0 || m_bPreviewMode || !m_pD3D9Ex) {
			// D3DSWAPEFFECT_FLIPEX is Ex-only, so a plain device always uses COPY
			m_d3dpp.SwapEffect = D3DSWAPEFFECT_COPY;
		}
		else {
			m_d3dpp.SwapEffect = D3DSWAPEFFECT_FLIPEX;
		}
		m_d3dpp.BackBufferCount = m_d3dpp.SwapEffect == D3DSWAPEFFECT_COPY ? 1 : 3;
		m_d3dpp.Flags = D3DPRESENTFLAG_VIDEO;
		// Desktop composition takes care of the VSYNC
		if (m_bCompositionEnabled) {
			m_d3dpp.PresentationInterval = m_ExtraSets.bVSync ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
		} else {
			m_d3dpp.PresentationInterval = m_ExtraSets.bVSync ? D3DPRESENT_INTERVAL_IMMEDIATE : D3DPRESENT_INTERVAL_ONE;
		}

		m_refreshRate = d3ddmEx.RefreshRate;
		m_d3dpp.BackBufferWidth = m_d3dpp.SwapEffect == D3DSWAPEFFECT_COPY ? backBufferSize.cx : m_windowRect.Width();
		m_d3dpp.BackBufferHeight = m_d3dpp.SwapEffect == D3DSWAPEFFECT_COPY ? backBufferSize.cy : m_windowRect.Height();

		bTryToReset = bTryToReset && m_pDevice9;
		if (bTryToReset) {
			bTryToReset = SUCCEEDED(hr = ResetDeviceCompat(m_pDevice9, m_pDevice9Ex, &m_d3dpp, nullptr));
			DLog(L"    => ResetEx(window) : %s", S_OK == hr ? L"S_OK" : GetWindowsErrorMessage(hr, m_hD3D9).GetString());
		}

		if (!bTryToReset) {
			m_pDevice9.Release();
			m_pDevice9Ex.Release();
			// We can get 0x8876086a here when switching from two displays to one display using Win + P (Windows 7)
			// Cause: We might not reinitialize dx correctly during the switch
			if (m_pD3D9Ex) {
				hr = m_pD3D9Ex->CreateDeviceEx(
						m_CurrentAdapter, D3DDEVTYPE_HAL, m_hWndVR ? m_hWndVR : m_hWnd,
						GetVertexProcessing() | D3DCREATE_FPU_PRESERVE | D3DCREATE_MULTITHREADED | D3DCREATE_ENABLE_PRESENTSTATS, //D3DCREATE_MANAGED
						&m_d3dpp, nullptr, &m_pDevice9Ex);
				m_pDevice9 = m_pDevice9Ex;
				DLog(L"    => CreateDeviceEx(window) : %s", S_OK == hr ? L"S_OK" : GetWindowsErrorMessage(hr, m_hD3D9).GetString());
			} else {
				hr = m_pD3D9->CreateDevice(
						m_CurrentAdapter, D3DDEVTYPE_HAL, m_hWndVR ? m_hWndVR : m_hWnd,
						GetVertexProcessing() | D3DCREATE_FPU_PRESERVE | D3DCREATE_MULTITHREADED,
						&m_d3dpp, &m_pDevice9);
				DLog(L"    => CreateDevice(window, plain) : %s", S_OK == hr ? L"S_OK" : GetWindowsErrorMessage(hr, m_hD3D9).GetString());
			}
		}

		if (m_pDevice9) {
			m_DisplayFmt = d3ddmEx.Format;
		}

		m_BackbufferFmt = m_d3dpp.BackBufferFormat;
	}

	if (m_pDevice9) {
		while (hr == D3DERR_DEVICELOST) {
			DLog(L"    => D3DERR_DEVICELOST. Trying to Reset.");
			hr = CheckDeviceStateCompat(m_pDevice9, m_pDevice9Ex, m_hWndVR ? m_hWndVR : m_hWnd);
		}
		if (hr == D3DERR_DEVICENOTRESET) {
			DLog(L"    => D3DERR_DEVICENOTRESET");
			hr = ResetDeviceCompat(m_pDevice9, m_pDevice9Ex, &m_d3dpp, m_bIsFullscreen ? &d3ddmEx : nullptr);
		}

		if (m_pDevice9Ex) {
			m_pDevice9Ex->SetGPUThreadPriority(7);
		}
	}

	DLog(L"    => CreateDevice() : %s", HR2Str(hr));

	if (FAILED(hr)) {
		_Error += L"CreateDevice() failed\n";
		_Error.AppendFormat(L"Error code: %s\n", HR2Str(hr));

		return hr;
	}

	if (!bTryToReset) {
#if DXVAHDVP
		m_pDXVAHD_VP.Release();
		m_pDXVAHD_Device.Release();
#endif
#if DXVA2VP
		m_pDXVA2_VP.Release();
		m_pDXVA2_VPService.Release();
#endif
	}

	m_MainThreadId = GetCurrentThreadId();

	// Initialize the rendering engine
	InitRenderingEngine();

	if (m_bEnableSubPic) {
		hr = InitializeISR(_Error, m_bIsFullscreen ? m_ScreenSize : backBufferSize);
		if (FAILED(hr)) {
			return hr;
		}
	}

	m_LastAdapterCheck = GetPerfCounter();

	m_strProcessingFmt = GetD3DFormatStr(m_SurfaceFmt);
	m_strBackbufferFmt = GetD3DFormatStr(m_BackbufferFmt);

	// The raster-status device is only for stats. In the NVIDIA 3D Vision mode a second device beside the
	// exclusive fullscreen one could disturb the stereo driver, so don't create it there.
	if (!m_pDevice9Refresh && !(IsPlainD3D9Mode() && m_bIsFullscreen)) {
		D3DPRESENT_PARAMETERS d3dpp = { 0 };
		d3dpp.Windowed = TRUE;
		d3dpp.BackBufferWidth = 640;
		d3dpp.BackBufferHeight = 480;
		d3dpp.BackBufferCount = 0;
		d3dpp.BackBufferFormat = m_d3dpp.BackBufferFormat;
		d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;
		d3dpp.Flags = D3DPRESENTFLAG_VIDEO;

		if (m_pD3D9Ex) {
			CComPtr<IDirect3DDevice9Ex> pDevice9ExRefresh;
			hr = m_pD3D9Ex->CreateDeviceEx(
					m_CurrentAdapter, D3DDEVTYPE_HAL, GetShellWindow(),
					D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED | D3DCREATE_FPU_PRESERVE,
					&d3dpp, nullptr, &pDevice9ExRefresh);
			m_pDevice9Refresh = pDevice9ExRefresh;
			DLog(L"    => CreateDeviceEx(m_pDevice9Refresh) : %s", S_OK == hr ? L"S_OK" : GetWindowsErrorMessage(hr, m_hD3D9).GetString());
		} else {
			hr = m_pD3D9->CreateDevice(
					m_CurrentAdapter, D3DDEVTYPE_HAL, GetShellWindow(),
					D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_MULTITHREADED | D3DCREATE_FPU_PRESERVE,
					&d3dpp, &m_pDevice9Refresh);
			DLog(L"    => CreateDevice(m_pDevice9Refresh, plain) : %s", S_OK == hr ? L"S_OK" : GetWindowsErrorMessage(hr, m_hD3D9).GetString());
		}
	}

	if (!bTryToReset) {
		m_Font3D.InvalidateDeviceObjects();
		HRESULT hr2 = m_Font3D.InitDeviceObjects(m_pDevice9);
		DLogIf(FAILED(hr2), L"m_Font3D initialization failed with error %s", HR2Str(hr2));
		m_bFont3DUpdate = true;

		OnResetDevice();
	}

	return S_OK;
}

HRESULT CDX9AllocatorPresenter::AllocSurfaces()
{
	CAutoLock cAutoLock(this);
	CAutoLock cRenderLock(&m_RenderLock);

	return CreateVideoSurfaces();
}

HRESULT CDX9AllocatorPresenter::ResetD3D9Device()
{
	DLog(L"CDX9AllocatorPresenter::ResetD3D9Device()");

	CAutoLock cRenderLock(&m_RenderLock);

	if (!m_pD3D9Ex || m_bNV3DDevice || IsPlainD3D9Mode()) {
		// The NVIDIA device: ResetDevice() decides if it can stay.
		// A plain device can't be Reset while D3DPOOL_DEFAULT resources (video surfaces, textures, subpics) exist,
		// so request a full device re-creation instead (the callers send a reset request on failure).
		DLog(L"    => plain D3D9 or NVIDIA 3D device: ask for ResetDevice()");
		return E_FAIL;
	}

	CSize backBufferSize;
	GetMaxResolution(m_pD3D9, backBufferSize);

	D3DDISPLAYMODEEX d3ddmEx = { sizeof(d3ddmEx) };
	GetAdapterDisplayModeCompat(m_pD3D9, m_pD3D9Ex, m_CurrentAdapter, &d3ddmEx);

	if (m_ScreenSize.cx != d3ddmEx.Width || m_ScreenSize.cy != d3ddmEx.Height) {
		m_ScreenSize.SetSize(d3ddmEx.Width, d3ddmEx.Height);
		FreeScreenTextures();
	}

	// Windows stereo: the shared eye textures are made again by Paint() (and the presenter reopens them) after every reset
	WinStereoReleaseSurfaces();

	HRESULT hr = E_FAIL;

	if (m_bIsFullscreen) {
		d3ddmEx.Format = m_d3dpp.BackBufferFormat;
		m_d3dpp.FullScreen_RefreshRateInHz = m_refreshRate = d3ddmEx.RefreshRate;
		m_d3dpp.BackBufferWidth = m_ScreenSize.cx;
		m_d3dpp.BackBufferHeight = m_ScreenSize.cy;

		hr = ResetDeviceCompat(m_pDevice9, m_pDevice9Ex, &m_d3dpp, &d3ddmEx);
	} else {
		m_refreshRate = d3ddmEx.RefreshRate;
		m_d3dpp.BackBufferWidth = m_d3dpp.SwapEffect == D3DSWAPEFFECT_COPY ? backBufferSize.cx : m_windowRect.Width();
		m_d3dpp.BackBufferHeight = m_d3dpp.SwapEffect == D3DSWAPEFFECT_COPY ? backBufferSize.cy : m_windowRect.Height();

		hr = ResetDeviceCompat(m_pDevice9, m_pDevice9Ex, &m_d3dpp, nullptr);
	}

	DLog(L"    => ResetEx() return : %s", S_OK == hr ? L"S_OK" : GetWindowsErrorMessage(hr, m_hD3D9).GetString());

	while (hr == D3DERR_DEVICELOST) {
		DLog(L"    => D3DERR_DEVICELOST. Trying to Reset.");
		hr = CheckDeviceStateCompat(m_pDevice9, m_pDevice9Ex, m_hWndVR ? m_hWndVR : m_hWnd);
	}

	if (SUCCEEDED(hr) && m_bEnableSubPic) {
		CString _Error;
		hr = InitializeISR(_Error, m_bIsFullscreen ? m_ScreenSize : backBufferSize);
	}

	return hr;
}

HRESULT CDX9AllocatorPresenter::InitializeISR(CString& _Error, const CSize& desktopSize)
{
	CComPtr<ISubPicProvider> pSubPicProvider;
	if (m_pSubPicQueue) {
		m_pSubPicQueue->GetSubPicProvider(&pSubPicProvider);
	}

	InitMaxSubtitleTextureSize(m_SubpicSets.iMaxTexWidth, desktopSize);

	if (m_pSubPicAllocator) {
		m_pSubPicAllocator->ChangeDevice(m_pDevice9);
	} else {
		m_pSubPicAllocator = DNew CDX9SubPicAllocator(m_pDevice9, m_maxSubtitleTextureSize, 0);
	}
	if (!m_pSubPicAllocator) {
		_Error += L"CDX9SubPicAllocator failed\n";
		return E_FAIL;
	}

	HRESULT hr = S_OK;
	if (!m_pSubPicQueue) {
		CAutoLock cAutoLock(this);
		m_pSubPicQueue = m_SubpicSets.nCount > 0
						 ? (ISubPicQueue*)DNew CSubPicQueue(m_SubpicSets.nCount, !m_SubpicSets.bAnimationWhenBuffering, m_SubpicSets.bAllowDrop, m_pSubPicAllocator, &hr)
						 : (ISubPicQueue*)DNew CSubPicQueueNoThread(!m_SubpicSets.bAnimationWhenBuffering, m_pSubPicAllocator, &hr);
	} else {
		m_pSubPicQueue->Invalidate();
	}

	if (!m_pSubPicQueue || FAILED(hr)) {
		_Error += L"m_pSubPicQueue failed\n";
		return E_FAIL;
	}

	if (pSubPicProvider) {
		m_pSubPicQueue->SetSubPicProvider(pSubPicProvider);
	}

	return hr;
}

void CDX9AllocatorPresenter::DeleteSurfaces()
{
	CAutoLock cAutoLock(this);
	CAutoLock cRenderLock(&m_RenderLock);

	FreeVideoSurfaces();
}

UINT CDX9AllocatorPresenter::GetAdapter(IDirect3D9* pD3D)
{
	if (m_hWnd == nullptr || pD3D == nullptr) {
		return D3DADAPTER_DEFAULT;
	}

	m_D3D9Device.Empty();
	m_D3D9DeviceName.Empty();
	m_D3D9VendorId = 0;

	if (pD3D->GetAdapterCount() > 1 && m_ExtraSets.sD3DRenderDevice.GetLength() > 0) {
		WCHAR strGUID[50] = { 0 };
		D3DADAPTER_IDENTIFIER9 adapterIdentifier;

		for (UINT adp = 0, num_adp = pD3D->GetAdapterCount(); adp < num_adp; ++adp) {
			if (pD3D->GetAdapterIdentifier(adp, 0, &adapterIdentifier) == S_OK) {
				if ((::StringFromGUID2(adapterIdentifier.DeviceIdentifier, strGUID, 50) > 0) && (m_ExtraSets.sD3DRenderDevice == strGUID)) {
					m_D3D9Device     = adapterIdentifier.Description;
					m_D3D9DeviceName = adapterIdentifier.DeviceName;
					m_D3D9VendorId   = adapterIdentifier.VendorId;

					m_D3D9Device.Trim();
					m_D3D9DeviceName.Trim();

					return adp;
				}
			}
		}
	}

	HMONITOR hMonitor = MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST);
	if (hMonitor == nullptr) {
		return D3DADAPTER_DEFAULT;
	}

	for (UINT adp = 0, num_adp = pD3D->GetAdapterCount(); adp < num_adp; ++adp) {
		HMONITOR hAdpMon = pD3D->GetAdapterMonitor(adp);
		if (hAdpMon == hMonitor) {
			D3DADAPTER_IDENTIFIER9 adapterIdentifier;
			if (pD3D->GetAdapterIdentifier(adp, 0, &adapterIdentifier) == S_OK) {
				m_D3D9Device     = adapterIdentifier.Description;
				m_D3D9DeviceName = adapterIdentifier.DeviceName;
				m_D3D9VendorId   = adapterIdentifier.VendorId;

				m_D3D9Device.Trim();
				m_D3D9DeviceName.Trim();
			}
			return adp;
		}
	}

	return D3DADAPTER_DEFAULT;
}

DWORD CDX9AllocatorPresenter::GetVertexProcessing()
{
	HRESULT hr;
	D3DCAPS9 caps;

	hr = m_pD3D9->GetDeviceCaps(m_CurrentAdapter, D3DDEVTYPE_HAL, &caps);
	if (FAILED(hr)) {
		return D3DCREATE_SOFTWARE_VERTEXPROCESSING;
	}

	if ((caps.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT) == 0 ||
			caps.VertexShaderVersion < D3DVS_VERSION(2, 0)) {
		return D3DCREATE_SOFTWARE_VERTEXPROCESSING;
	}

	return D3DCREATE_HARDWARE_VERTEXPROCESSING;
}

// IAllocatorPresenter

void CDX9AllocatorPresenter::CalculateJitter(LONGLONG PerfCounter)
{
	// Calculate the jitter!
	LONGLONG curJitter = PerfCounter - m_llLastPerf;
	if (llabs(curJitter) <= (INT_MAX / NB_JITTER)) { // filter out very large jetter values
		m_nNextJitter = (m_nNextJitter + 1) % NB_JITTER;
		m_Jitters[m_nNextJitter] = (int)curJitter;

		m_MaxJitter = MINLONG64;
		m_MinJitter = MAXLONG64;

		// Calculate the real FPS
		int JitterSum = 0;
		int OneSecSum = 0;
		int OneSecCount = 0;
		for (unsigned i = 0; i < NB_JITTER; i++) {
			JitterSum += m_Jitters[i];
			if (OneSecSum < 10000000) {
				unsigned index = (NB_JITTER + m_nNextJitter - i) % NB_JITTER;
				OneSecSum += m_Jitters[index];
				OneSecCount++;
			}
		}

		int FrameTimeMean = JitterSum / NB_JITTER;
		__int64 DeviationSum = 0;
		for (const auto& jitter : m_Jitters) {
			int Deviation = jitter - FrameTimeMean;
			DeviationSum += (__int64)Deviation * Deviation;
			if (m_MaxJitter < Deviation) m_MaxJitter = Deviation;
			if (m_MinJitter > Deviation) m_MinJitter = Deviation;
		}

		m_iJitterMean = FrameTimeMean;
		m_fJitterStdDev = sqrt(DeviationSum / NB_JITTER);
		m_fAvrFps = 10000000.0 * OneSecCount / OneSecSum;
	}

	m_llLastPerf = PerfCounter;
}

bool CDX9AllocatorPresenter::GetVBlank(int &_ScanLine, int &_bInVBlank, bool _bMeasureTime)
{
	LONGLONG llPerf = 0;
	if (_bMeasureTime) {
		llPerf = GetPerfCounter();
	}

	int ScanLine = 0;
	_ScanLine = 0;
	_bInVBlank = 0;
	D3DRASTER_STATUS RasterStatus;
	if (m_pDevice9->GetRasterStatus(0, &RasterStatus) != S_OK) {
		return false;
	}
	ScanLine = RasterStatus.ScanLine;
	_bInVBlank = RasterStatus.InVBlank;

	if (_bMeasureTime) {
		m_VBlankMax = std::max(m_VBlankMax, ScanLine);
		if (ScanLine != 0 && !_bInVBlank) {
			m_VBlankMinCalc = std::min(m_VBlankMinCalc, ScanLine);
		}
		m_VBlankMin = m_VBlankMax - m_ScreenSize.cy;
	}
	if (_bInVBlank) {
		_ScanLine = 0;
	} else if (m_VBlankMin != 300000) {
		_ScanLine = ScanLine - m_VBlankMin;
	} else {
		_ScanLine = ScanLine;
	}

	if (_bMeasureTime) {
		LONGLONG Time = GetPerfCounter() - llPerf;
		if (Time > 5000000) { // 0.5 sec
			DLog(L"GetVBlank too long (%f sec)", Time / 10000000.0);
		}
		m_RasterStatusWaitTimeMaxCalc = std::max(m_RasterStatusWaitTimeMaxCalc, Time);
	}

	return true;
}

bool CDX9AllocatorPresenter::WaitForVBlankRange(int &_RasterStart, int _RasterSize, bool _bWaitIfInside, bool _bNeedAccurate, bool _bMeasure, HANDLE& lockOwner)
{
	if (_bMeasure) {
		m_RasterStatusWaitTimeMaxCalc = 0;
	}
	bool bWaited = false;
	int ScanLine = 0;
	int InVBlank = 0;
	LONGLONG llPerf = 0;
	if (_bMeasure) {
		llPerf = GetPerfCounter();
	}
	GetVBlank(ScanLine, InVBlank, _bMeasure);
	if (_bMeasure) {
		m_VBlankStartWait = ScanLine;
	}

	static bool bOneWait = true;
	if (bOneWait && _bMeasure) {
		bOneWait = false;
		// If we are already in the wanted interval we need to wait until we aren't, this improves sync when for example you are playing 23.976 Hz material on a 24 Hz refresh rate
		int nInVBlank = 0;
		for (int i = 0; i < 50; i++) { // to prevent infinite loop
			if (!GetVBlank(ScanLine, InVBlank, _bMeasure)) {
				break;
			}

			if (InVBlank && nInVBlank == 0) {
				nInVBlank = 1;
			} else if (!InVBlank && nInVBlank == 1) {
				nInVBlank = 2;
			} else if (InVBlank && nInVBlank == 2) {
				nInVBlank = 3;
			} else if (!InVBlank && nInVBlank == 3) {
				break;
			}
		}
	}
	if (_bWaitIfInside) {
		int ScanLineDiff = long(ScanLine) - _RasterStart;
		if (ScanLineDiff > m_ScreenSize.cy / 2) {
			ScanLineDiff -= m_ScreenSize.cy;
		} else if (ScanLineDiff < -m_ScreenSize.cy / 2) {
			ScanLineDiff += m_ScreenSize.cy;
		}

		if (ScanLineDiff >= 0 && ScanLineDiff <= _RasterSize) {
			bWaited = true;
			// If we are already in the wanted interval we need to wait until we aren't, this improves sync when for example you are playing 23.976 Hz material on a 24 Hz refresh rate
			int LastLineDiff = ScanLineDiff;
			for (int i = 0; i < 50; i++) { // to prevent infinite loop
				if (!GetVBlank(ScanLine, InVBlank, _bMeasure)) {
					break;
				}
				int ScanLineDiff = long(ScanLine) - _RasterStart;
				if (ScanLineDiff > m_ScreenSize.cy / 2) {
					ScanLineDiff -= m_ScreenSize.cy;
				} else if (ScanLineDiff < -m_ScreenSize.cy / 2) {
					ScanLineDiff += m_ScreenSize.cy;
				}
				if (!(ScanLineDiff >= 0 && ScanLineDiff <= _RasterSize) || (LastLineDiff < 0 && ScanLineDiff > 0)) {
					break;
				}
				LastLineDiff = ScanLineDiff;
				Sleep(1); // Just sleep
			}
		}
	}
	double RefreshRate = GetRefreshRate();
	LONG ScanLines = GetScanLines();
	int MinRange = std::clamp(long(0.0015 * double(ScanLines) * RefreshRate + 0.5), 5L, ScanLines/3); // 1.5 ms or max 33 % of Time
	int NoSleepStart = _RasterStart - MinRange;
	int NoSleepRange = MinRange;
	if (NoSleepStart < 0) {
		NoSleepStart += m_ScreenSize.cy;
	}

	int MinRange2 = std::clamp(long(0.0050 * double(ScanLines) * RefreshRate + 0.5), 5L, ScanLines/3); // 5 ms or max 33 % of Time
	int D3DDevLockStart = _RasterStart - MinRange2;
	int D3DDevLockRange = MinRange2;
	if (D3DDevLockStart < 0) {
		D3DDevLockStart += m_ScreenSize.cy;
	}

	int ScanLineDiff = ScanLine - _RasterStart;
	if (ScanLineDiff > m_ScreenSize.cy / 2) {
		ScanLineDiff -= m_ScreenSize.cy;
	} else if (ScanLineDiff < -m_ScreenSize.cy / 2) {
		ScanLineDiff += m_ScreenSize.cy;
	}
	int LastLineDiff = ScanLineDiff;


	int ScanLineDiffSleep = long(ScanLine) - NoSleepStart;
	if (ScanLineDiffSleep > m_ScreenSize.cy / 2) {
		ScanLineDiffSleep -= m_ScreenSize.cy;
	} else if (ScanLineDiffSleep < -m_ScreenSize.cy / 2) {
		ScanLineDiffSleep += m_ScreenSize.cy;
	}
	int LastLineDiffSleep = ScanLineDiffSleep;


	int ScanLineDiffLock = long(ScanLine) - D3DDevLockStart;
	if (ScanLineDiffLock > m_ScreenSize.cy / 2) {
		ScanLineDiffLock -= m_ScreenSize.cy;
	} else if (ScanLineDiffLock < -m_ScreenSize.cy / 2) {
		ScanLineDiffLock += m_ScreenSize.cy;
	}
	int LastLineDiffLock = ScanLineDiffLock;

	LONGLONG llPerfLock = 0;

	for (int i = 0; i < 50; i++) { // to prevent infinite loop
		if (!GetVBlank(ScanLine, InVBlank, _bMeasure)) {
			break;
		}
		int ScanLineDiff = long(ScanLine) - _RasterStart;
		if (ScanLineDiff > m_ScreenSize.cy / 2) {
			ScanLineDiff -= m_ScreenSize.cy;
		} else if (ScanLineDiff < -m_ScreenSize.cy / 2) {
			ScanLineDiff += m_ScreenSize.cy;
		}
		if ((ScanLineDiff >= 0 && ScanLineDiff <= _RasterSize) || (LastLineDiff < 0 && ScanLineDiff > 0)) {
			break;
		}

		LastLineDiff = ScanLineDiff;

		bWaited = true;

		int ScanLineDiffLock = long(ScanLine) - D3DDevLockStart;
		if (ScanLineDiffLock > m_ScreenSize.cy / 2) {
			ScanLineDiffLock -= m_ScreenSize.cy;
		} else if (ScanLineDiffLock < -m_ScreenSize.cy / 2) {
			ScanLineDiffLock += m_ScreenSize.cy;
		}

		if ((ScanLineDiffLock >= 0 && ScanLineDiffLock <= D3DDevLockRange) || (LastLineDiffLock < 0 && ScanLineDiffLock > 0)) {
			if (!lockOwner && _bMeasure) {
				llPerfLock = GetPerfCounter();
				lockOwner = LockD3DDevice();
			}
		}
		LastLineDiffLock = ScanLineDiffLock;


		int ScanLineDiffSleep = long(ScanLine) - NoSleepStart;
		if (ScanLineDiffSleep > m_ScreenSize.cy / 2) {
			ScanLineDiffSleep -= m_ScreenSize.cy;
		} else if (ScanLineDiffSleep < -m_ScreenSize.cy / 2) {
			ScanLineDiffSleep += m_ScreenSize.cy;
		}

		if (!((ScanLineDiffSleep >= 0 && ScanLineDiffSleep <= NoSleepRange) || (LastLineDiffSleep < 0 && ScanLineDiffSleep > 0)) || !_bNeedAccurate) {
			//TRACE("%d\n", RasterStatus.ScanLine);
			Sleep(1); // Don't sleep for the last 1.5 ms scan lines, so we get maximum precision
		}
		LastLineDiffSleep = ScanLineDiffSleep;
	}
	_RasterStart = ScanLine;
	if (_bMeasure) {
		m_VBlankEndWait = ScanLine;
		m_VBlankWaitTime = GetPerfCounter() - llPerf;

		if (lockOwner) {
			m_VBlankLockTime = GetPerfCounter() - llPerfLock;
		} else {
			m_VBlankLockTime = 0;
		}

		m_RasterStatusWaitTime = m_RasterStatusWaitTimeMaxCalc;
		expand_range(m_RasterStatusWaitTime, m_RasterStatusWaitTimeMin, m_RasterStatusWaitTimeMax);
	}

	return bWaited;
}

int CDX9AllocatorPresenter::GetVBlackPos()
{
	const int WaitRange = std::max(m_ScreenSize.cy / 40, 5L);
	if (!m_bCompositionEnabled) {
		const int MinRange = std::clamp(long(0.005 * double(m_ScreenSize.cy) * GetRefreshRate() + 0.5), 5L, m_ScreenSize.cy / 3); // 5  ms or max 33 % of Time
		const int WaitFor = m_ScreenSize.cy - (MinRange + WaitRange);
		return WaitFor;
	} else {
		const int WaitFor = m_ScreenSize.cy / 2;
		return WaitFor;
	}
}

bool CDX9AllocatorPresenter::WaitForVBlank(bool &_Waited, HANDLE& lockOwner)
{
	if (!m_ExtraSets.bVSyncInternal) {
		_Waited = true;
		m_VBlankWaitTime = 0;
		m_VBlankLockTime = 0;
		m_VBlankEndWait = 0;
		m_VBlankStartWait = 0;
		return true;
	}

	const auto bCompositionEnabled = m_bCompositionEnabled;
	int WaitFor = GetVBlackPos();

	if (!bCompositionEnabled) {
		_Waited = WaitForVBlankRange(WaitFor, 0, false, true, true, lockOwner);
		return true;
	} else {
		// Instead we wait for VBlack after the present, this seems to fix the stuttering problem. It's also possible to fix by removing the Sleep above, but that isn't an option.
		WaitForVBlankRange(WaitFor, 0, false, true, true, lockOwner);
		return false;
	}
}

STDMETHODIMP CDX9AllocatorPresenter::DisableSubPicInitialization()
{
	if (m_pDevice9) {
		// must be called before calling CreateRenderer
		return E_ILLEGAL_METHOD_CALL;
	}

	m_bEnableSubPic = false;

	return S_OK;
}

STDMETHODIMP CDX9AllocatorPresenter::EnablePreviewModeInitialization()
{
	if (m_pDevice9) {
		// must be called before calling CreateRenderer
		return E_ILLEGAL_METHOD_CALL;
	}

	m_bPreviewMode = true;
	m_bNeedCreateWindow = false;

	return S_OK;
}

// the upper (0) or lower (1) half
static CRect HalfRect(const CRect& rc, const int half)
{
	const int yMid = rc.top + rc.Height() / 2;
	return half ? CRect(rc.left, yMid, rc.right, rc.bottom) : CRect(rc.left, rc.top, rc.right, yMid);
}

STDMETHODIMP_(bool) CDX9AllocatorPresenter::Paint(bool fAll)
{
	if (m_bPendingResetDevice) {
		SendResetRequest();
		return false;
	}

	if (m_bResizingDevice) {
		return false;
	}

#if 0
	if (TryEnterCriticalSection (&(CRITICAL_SECTION &)(*((CCritSec *)this)))) {
		LeaveCriticalSection((&(CRITICAL_SECTION &)(*((CCritSec *)this))));
	} else {
		__debugbreak();
	}
#endif

	LONGLONG StartPaint = GetPerfCounter();
	CAutoLock cRenderLock(&m_RenderLock);

	if (m_windowRect.right <= m_windowRect.left || m_windowRect.bottom <= m_windowRect.top
			|| m_nativeVideoSize.cx <= 0 || m_nativeVideoSize.cy <= 0) {
		if (m_OrderedPaint) {
			--m_OrderedPaint;
		}

		return false;
	}

	HRESULT hr = S_OK;
	// STEREO3D_TopBottom_to_NV3D: the eye images come from the source layout (see GetEyeSrcRects: the W x 2H stacked MVC frame,
	// a top-bottom or side by side file, or a 2D frame used for both eyes).
	// Exclusive fullscreen: both eyes are rendered one after another into the back buffer and copied to the halves of
	// the NV3D surface. Windowed: NVIDIA can't do stereo, only the left eye is shown as normal 2D.
	// Per-eye rendering: each of the three MPC-3D outputs renders the left and the right eye one after the other with the same
	// shaders, scaling and overlays as a 2D frame would get, then puts them together (NV3D surface, side by side, frame packed).
	const bool bNV3D = (IsNV3DMode() && !m_bPreviewMode && m_nativeVideoSize.cy >= 2);
	const bool bNV3DStereo = bNV3D && m_bIsFullscreen;
	// STEREO3D_TopBottom_to_SBS_Full/Half: both eyes are rendered into the left/right half of the video rect (any device, windowed or fullscreen)
	const bool bSBS = (IsSBSMode() && !m_bPreviewMode);
	// STEREO3D_TopBottom_to_FramePacked: both eyes are rendered into the top / bottom part of the video rect, a black gap between them
	const bool bFP = (IsFramePackedCustom() && !m_bPreviewMode);
	// STEREO3D_TopBottom_to_WinStereo: both eyes at full size into the shared textures, shown by the DXGI stereo presenter. Without a
	// usable presenter (no D3D11, no 9Ex device) the left eye is shown as normal 2D.
	const bool bWinStereoMode = (IsWinStereo() && !m_bPreviewMode);
	const bool bWS = (bWinStereoMode && m_pDevice9Ex && m_WinStereo.IsUsable());
	const bool bStereo3DTransform = (m_Stereo3DSets.iTransform != STEREO3D_AsIs && !m_bPreviewMode && !bNV3D && !bSBS && !bFP && !IsWinStereo());

	m_pDevice9->BeginScene();

	CComPtr<IDirect3DSurface9> pBackBuffer;
	m_pDevice9->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pBackBuffer);

	// Clear the backbuffer
	m_pDevice9->SetRenderTarget(0, pBackBuffer);
	hr = m_pDevice9->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);

	CRect rSrcVid(CPoint(0, 0), m_nativeVideoSize);
	CRect rDstVid(m_videoRect);

	CRect rSrcPri(CPoint(0, 0), m_windowRect.Size());
	CRect rDstPri(m_windowRect);

	// source rects of the eyes from the source layout (2D, side by side, top-bottom): the whole frame, halves, or swapped halves.
	// m_videoRect/m_windowRect are per eye (the player uses GetVideoSize/GetVideoSizeAR, which report one eye).
	CRect rSrcEye[2];
	GetEyeSrcRects(rSrcEye);
	if (bNV3D || (bWinStereoMode && !bWS)) {
		rSrcVid = rSrcEye[0]; // NV3D windowed / no Windows stereo: only the left eye is shown as normal 2D
	}

	// subtitles, OSD bitmap and statistics. The render target must be set (the back buffer) and the rects are in its pixels.
	// rcWnd/rcVid: the window and video rect the overlays are mapped to (SBS: the half of the window / video rect of one eye)
	// eye: 0 left, 1 right. pClip: the scissor rect that is in force (nullptr: scissor test off), restored after the subtitles.
	auto DrawOverlays = [&](const int xSubtitlesOffset, const CRect& rcWnd, const CRect& rcVid, const int eye, const CRect* pClip, const bool bStereoEye) {
		// paint subtitles on the backbuffer
		CComPtr<ISubPic> pSubPic;
		if (m_bEnableSubPic && LookupCurrentSubPic(pSubPic)) {
			if (!bStereoEye && m_Stereo3DSets.bStackedEyes && m_Stereo3DSets.iMode == SUBPIC_STEREO_NONE) {
				// both eyes one above the other (left on top): once in each half, with the depth offset of the disc
				for (int half = 0; half < 2; half++) {
					AlphaBltSubPic(pSubPic, HalfRect(rcWnd, half), HalfRect(rcVid, half), half ? -xSubtitlesOffset : xSubtitlesOffset, true);
				}
			} else if (!IsSBSTBSource()) {
				// 2D, MVC and stacked frames: one picture drawn whole, with the depth offset of the disc
				AlphaBltSubPic(pSubPic, rcWnd, rcVid, xSubtitlesOffset);
			} else {
				// side by side / top-bottom file: the mode says which part of the subtitle picture this eye shows.
				// The offset of MVC discs (a default of 4 when a file has none) is not a depth for these files, the setting is.
				const int mode = ResolveSubtitleMode(pSubPic);

				// disparity of the setting, scaled from a 1920 wide eye to this one; the left eye moves right, the right eye left
				// (positive: in front of the screen). Not for the split mode: its copies carry their own depth.
				const int dx = (bStereoEye && mode != STEREO3D_SUBS_SPLIT)
							   ? (eye ? -1 : 1) * MulDiv(m_Stereo3DSets.iSubtitleDepth, rcVid.Width(), 2 * 1920) : 0;

				if (mode == STEREO3D_SUBS_WHOLE) {
					CRect rcSubWnd(rcWnd);
					CRect rcSubVid(rcVid);
					rcSubWnd.OffsetRect(dx, 0);
					rcSubVid.OffsetRect(dx, 0);
					AlphaBltSubPic(pSubPic, rcSubWnd, rcSubVid, 0);
				} else {
					// the subtitle picture is mapped to a virtual video rect of twice the size, the real one being the half of the eye
					// (the other half is outside it), and clipped to the real video rect. The picture is stretched to the whole frame
					// like the video is, not fitted by its own aspect ratio. Split: this eye's half; left copy: the half of the left eye
					// for both eyes, placed as the split places it for the left eye.
					CRect rcSubWnd(rcWnd);
					CRect rcSubVid(rcVid);
					const bool bSecondHalf = EyeSrcHalf(mode == STEREO3D_SUBS_LEFT ? 0 : eye) != 0;
					if (EffectiveSourceLayout() == STEREO3D_SRC_TB) {
						if (bSecondHalf) {
							rcSubVid.top -= rcVid.Height();
							rcSubWnd.top -= rcWnd.Height();
						} else {
							rcSubVid.bottom += rcVid.Height();
							rcSubWnd.bottom += rcWnd.Height();
						}
					} else {
						if (bSecondHalf) {
							rcSubVid.left -= rcVid.Width();
							rcSubWnd.left -= rcWnd.Width();
						} else {
							rcSubVid.right += rcVid.Width();
							rcSubWnd.right += rcWnd.Width();
						}
					}
					rcSubWnd.OffsetRect(dx, 0);
					rcSubVid.OffsetRect(dx, 0);

					CRect rcClip(pClip ? *pClip : rcWnd);
					rcClip.IntersectRect(rcClip, rcVid);
					rcClip.IntersectRect(rcClip, rSrcPri); // inside the back buffer
					if (!rcClip.IsRectEmpty()) {
						const RECT rcScissor = rcClip;
						m_pDevice9->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
						m_pDevice9->SetScissorRect(&rcScissor);

						AlphaBltSubPic(pSubPic, rcSubWnd, rcSubVid, 0, true);

						// back to the state of the caller
						if (pClip) {
							const RECT rcPrev = *pClip;
							m_pDevice9->SetScissorRect(&rcPrev);
						} else {
							m_pDevice9->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
						}
					}
				}
			}
		}

		// Blu-ray menu graphics, over the video frame (same place in both eyes)
		if (!bStereoEye && (m_Stereo3DSets.bStackedEyes || m_Stereo3DSets.iTransform == STEREO3D_HalfOverUnder_to_Interlace)) {
			// both eyes one above the other
			DrawMenuOverlay(HalfRect(rcVid, 0));
			DrawMenuOverlay(HalfRect(rcVid, 1));
		} else {
			DrawMenuOverlay(rcVid);
		}

		if (m_bAlphaBitmapEnable && m_pAlphaBitmapTexture) {
			const int xOffsetInPixels = 4;

			CRect rcDst(rcWnd);
			if (m_Stereo3DSets.iMode == SUBPIC_STEREO_SIDEBYSIDE) {
				CRect rcTemp(rcDst);
				rcTemp.right -= rcTemp.Width() / 2;
				rcTemp.OffsetRect(-xOffsetInPixels, 0);

				AlphaBlt(rSrcPri, rcTemp, m_pAlphaBitmapTexture);

				rcDst.left += rcDst.Width() / 2;
				rcTemp.OffsetRect(xOffsetInPixels * 2, 0);
			} else if (m_Stereo3DSets.iMode == SUBPIC_STEREO_TOPANDBOTTOM || m_Stereo3DSets.iTransform == STEREO3D_HalfOverUnder_to_Interlace) {
				CRect rcTemp(rcDst);
				rcTemp.bottom -= rcTemp.Height() / 2;
				rcTemp.OffsetRect(-xOffsetInPixels, 0);

				AlphaBlt(rSrcPri, rcTemp, m_pAlphaBitmapTexture);

				rcDst.top += rcDst.Height() / 2;
				rcTemp.OffsetRect(xOffsetInPixels * 2, 0);
			}

			if (!bStereoEye && m_Stereo3DSets.iOsdSplit == STEREO3D_OSDSPLIT_SBS) {
				// MPC-3D: a 2D picture the TV splits side by side: the OSD once in each half, squeezed (the TV stretches it back)
				CRect rcHalf(rcDst);
				rcHalf.right = rcDst.left + rcDst.Width() / 2;
				AlphaBlt(rSrcPri, rcHalf, m_pAlphaBitmapTexture);
				rcDst.left = rcHalf.right;
			} else if (!bStereoEye && m_Stereo3DSets.iOsdSplit == STEREO3D_OSDSPLIT_TB) {
				CRect rcHalf(rcDst);
				rcHalf.bottom = rcDst.top + rcDst.Height() / 2;
				AlphaBlt(rSrcPri, rcHalf, m_pAlphaBitmapTexture);
				rcDst.top = rcHalf.bottom;
			}

			CRect rcOsd(rSrcPri);
			if (bStereoEye && m_Stereo3DSets.iOsdSplit == STEREO3D_OSDSPLIT_FP) {
				rcOsd = CRect(CPoint(0, 0), rcWnd.Size()); // laid out for one eye by the player, not squeezed
			}
			AlphaBlt(rcOsd, rcDst, m_pAlphaBitmapTexture);
		}

		// MPC-3D: the mouse pointer, last, at the same place in each eye (the system pointer would be split by the TV)
		if (m_Stereo3DSets.bPointer) {
			if (bStereoEye) {
				DrawPointer(rcWnd);
			} else if (m_Stereo3DSets.iOsdSplit == STEREO3D_OSDSPLIT_SBS) {
				const int xMid = rcWnd.left + rcWnd.Width() / 2;
				DrawPointer(CRect(rcWnd.left, rcWnd.top, xMid, rcWnd.bottom));
				DrawPointer(CRect(xMid, rcWnd.top, rcWnd.right, rcWnd.bottom));
			} else if (m_Stereo3DSets.iOsdSplit == STEREO3D_OSDSPLIT_TB) {
				const int yMid = rcWnd.top + rcWnd.Height() / 2;
				DrawPointer(CRect(rcWnd.left, rcWnd.top, rcWnd.right, yMid));
				DrawPointer(CRect(rcWnd.left, yMid, rcWnd.right, rcWnd.bottom));
			}
		}
	};

	{
		// diagnostics: one line whenever the NV3D state of the presenters changes
		static int s_lastNV3DState = -1;
		static const void* s_lastPresenter = nullptr; // also log the first frame of every renderer
		const int state = (bNV3D ? 1 : 0) | (bNV3DStereo ? 2 : 0) | (m_pD3D9Ex ? 4 : 0) | (IsStereoSource() ? 8 : 0) | (bSBS ? 16 : 0) | (bFP ? 64 : 0) | (bWS ? 2048 : 0) | (EffectiveSourceLayout() << 8) | (m_Stereo3DSets.bSourceSwap ? 1024 : 0);
		if (state != s_lastNV3DState || s_lastPresenter != this) {
			s_lastNV3DState = state;
			s_lastPresenter = this;
			D3DSURFACE_DESC bbd = {};
			pBackBuffer->GetDesc(&bbd);
			DLog(L"CDX9AllocatorPresenter::Paint() NV3D=%d stereo=%d SBS=%d FP=%d WS=%d 9Ex=%d stereoSource=%d layout=%d (setting %d) swap=%d transform=%d fullscreen=%d video %dx%d backbuffer %ux%u",
				 bNV3D, bNV3DStereo, bSBS, bFP, bWS, !!m_pD3D9Ex, IsStereoSource(), EffectiveSourceLayout(), m_Stereo3DSets.iSourceLayout, m_Stereo3DSets.bSourceSwap, m_Stereo3DSets.iTransform, m_bIsFullscreen,
				 m_nativeVideoSize.cx, m_nativeVideoSize.cy, bbd.Width, bbd.Height);
		}
	}

	if (bNV3DStereo && m_bNV3DModeLost && m_d3dpp.Windowed) {
		m_pDevice9->SetRenderTarget(0, pBackBuffer);
		hr = m_pDevice9->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
	} else if (bNV3DStereo) {
		const int xSubOffset = GetStereoSubtitlesOffset(m_rtNow);
		IDirect3DSurface9* pEyeTarget = pBackBuffer;
		if (m_d3dpp.Windowed) {
			// Borderless: draw each eye into a surface that exists only once. The back buffer has a picture per eye here and gets
			// nothing but the blit with the signature. (m_pNV3DSurface is made by the first NV3DCopyEye().)
			D3DSURFACE_DESC bb = {}, desc = {};
			pBackBuffer->GetDesc(&bb);
			if (m_pNV3DEye && (FAILED(m_pNV3DEye->GetDesc(&desc)) || desc.Width != bb.Width || desc.Height != bb.Height)) {
				m_pNV3DEye.Release();
			}
			if (!m_pNV3DEye) {
				m_pNV3DSurface.Release();
				NV3DSurfaceMode(m_pDevice9, true);
				const HRESULT hrEye = m_pDevice9->CreateRenderTarget(bb.Width, bb.Height, bb.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &m_pNV3DEye, nullptr);
				const HRESULT hrCopy = m_pNV3DEye ? NV3DCopyEye(m_pNV3DEye, 0) : E_FAIL;
				NV3DSurfaceMode(m_pDevice9, false);
				DLog(L"CDX9AllocatorPresenter::Paint() : eye surfaces %ux%u : 0x%08x, 0x%08x", bb.Width, bb.Height, hrEye, hrCopy);
			}
			if (m_pNV3DEye) {
				pEyeTarget = m_pNV3DEye;
				m_pDevice9->SetRenderTarget(0, pEyeTarget);
				m_pDevice9->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
			}
		}
		for (int eye = 0; eye < 2; eye++) {
			// each eye is drawn into the back buffer or m_pNV3DEye (eye sized, so the video rect needs no offset) and then copied
			// to its half of m_pNV3DSurface. The eye offset of the subtitles is the same as for SUBPIC_STEREO_SIDEBYSIDE.
			if (eye) {
				m_pDevice9->SetRenderTarget(0, pEyeTarget);
				m_pDevice9->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
			}
			hr = RenderVideo(pEyeTarget, rSrcEye[eye], rDstVid);

			m_pDevice9->SetRenderTarget(0, pEyeTarget);
			// left eye shifted right, right eye shifted left for a positive offset: the subtitle is in front of the screen
			DrawOverlays(eye ? -xSubOffset : xSubOffset, rSrcPri, rDstVid, eye, nullptr, true);
			if (m_ExtraSets.iDisplayStats) {
				DrawStats();
			}

			m_pDevice9->SetRenderTarget(0, pBackBuffer);
			NV3DCopyEye(pEyeTarget, eye);
		}

		const HRESULT hrNV3D = NV3DPresent(pBackBuffer);
		DLogIf(m_nNV3DWaitFrames < 2 && m_llNV3DWaitStart, L"CDX9AllocatorPresenter::Paint() : both eyes to the driver: 0x%08x", hrNV3D);
		if (m_llNV3DWaitStart && ++m_nNV3DWaitFrames % 6 == 0) {
			// NVAPI says "on" after a few frames already, which need not be what the TV shows: go on for 5 s
			const LONGLONG llWaited = (GetPerfCounter() - m_llNV3DWaitStart) / 10000;
			const bool bEnd = llWaited > 5000;
			if (!m_bNV3DWaitOn || bEnd) {
				CString strWhen;
				strWhen.Format(L"after %u frames, %I64d ms", m_nNV3DWaitFrames, llWaited);
				m_bNV3DWaitOn = NV3DLogState(m_pDevice9, 0, strWhen);
				g_iNV3DState = m_bNV3DWaitOn ? 1 : bEnd ? 2 : 0;
			}
			if (bEnd) {
				m_llNV3DWaitStart = 0;
			}
		}
	} else if (bSBS) {
		const int xSubOffset = GetStereoSubtitlesOffset(m_rtNow);
		// eye 0 (left) / eye 1 (right) source rects: see GetEyeSrcRects (a 2D frame goes to both halves)
		const int xMidVid = rDstVid.left + rDstVid.Width() / 2;
		const int xMidWnd = rSrcPri.left + rSrcPri.Width() / 2;
		const CRect rDstEye[2] = { CRect(rDstVid.left, rDstVid.top, xMidVid, rDstVid.bottom), CRect(xMidVid, rDstVid.top, rDstVid.right, rDstVid.bottom) };
		const CRect rWndEye[2] = { CRect(rSrcPri.left, rSrcPri.top, xMidWnd, rSrcPri.bottom), CRect(xMidWnd, rSrcPri.top, rSrcPri.right, rSrcPri.bottom) };

		// no clear between the eyes. The scissor rect keeps the full size passes of RenderVideo (screen space shaders, final pass)
		// inside the half of the eye that is being drawn.
		m_pDevice9->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
		for (int eye = 0; eye < 2; eye++) {
			const RECT rcScissor = rWndEye[eye];
			m_pDevice9->SetScissorRect(&rcScissor);

			hr = RenderVideo(pBackBuffer, rSrcEye[eye], rDstEye[eye]);

			m_pDevice9->SetRenderTarget(0, pBackBuffer);
			// left eye shifted right, right eye shifted left for a positive offset: the subtitle is in front of the screen
			DrawOverlays(eye ? -xSubOffset : xSubOffset, rWndEye[eye], rDstEye[eye], eye, &rWndEye[eye], true);
		}
		m_pDevice9->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);

		// statistics once, over the whole picture
		if (m_ExtraSets.iDisplayStats) {
			DrawStats();
		}
	} else if (bFP) {
		const int xSubOffset = GetStereoSubtitlesOffset(m_rtNow);
		// eye 0 (left) / eye 1 (right) source rects: see GetEyeSrcRects (a 2D frame goes to both eyes)
		// the video rect is 1080 : 45 : 1080 (eye, gap, eye); the gap stays black from the Clear above.
		// At 2205 lines this is exactly lines 0..1080 and 1125..2205.
		const int hVid = rDstVid.Height();
		const int yEye0Bottom = rDstVid.top + MulDiv(hVid, 1080, 2205);
		const int yEye1Top = rDstVid.top + MulDiv(hVid, 1125, 2205);
		const CRect rDstEye[2] = { CRect(rDstVid.left, rDstVid.top, rDstVid.right, yEye0Bottom), CRect(rDstVid.left, yEye1Top, rDstVid.right, rDstVid.bottom) };
		// window rect of an eye: its video rect extended to the window width
		const CRect rWndEye[2] = { CRect(rSrcPri.left, rDstEye[0].top, rSrcPri.right, rDstEye[0].bottom), CRect(rSrcPri.left, rDstEye[1].top, rSrcPri.right, rDstEye[1].bottom) };

		// no clear between the eyes. The scissor rect keeps the full size passes of RenderVideo (screen space shaders, final pass)
		// inside the eye that is being drawn.
		m_pDevice9->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
		for (int eye = 0; eye < 2; eye++) {
			const RECT rcScissor = rWndEye[eye];
			m_pDevice9->SetScissorRect(&rcScissor);

			hr = RenderVideo(pBackBuffer, rSrcEye[eye], rDstEye[eye]);

			m_pDevice9->SetRenderTarget(0, pBackBuffer);
			// left eye shifted right, right eye shifted left for a positive offset: the subtitle is in front of the screen
			DrawOverlays(eye ? -xSubOffset : xSubOffset, rWndEye[eye], rDstEye[eye], eye, &rWndEye[eye], true);
		}
		m_pDevice9->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);

		// statistics once, over the whole picture
		if (m_ExtraSets.iDisplayStats) {
			DrawStats();
		}
	} else if (bWS) {
		const int xSubOffset = GetStereoSubtitlesOffset(m_rtNow);

		// what the presenter should show now: fullscreen (a stereo display mode) or in the window
		CWinStereoPresenter::Params wsp;
		wsp.hWndVideo = m_hWnd;
		wsp.rcWindow = m_windowRect;
		wsp.bFullscreen = WinStereoWantsFullscreen() && !CWinStereoPresenter::IsHeld();
		wsp.bPlayerFullscreen = CWinStereoPresenter::IsPlayerFullscreen() && !CWinStereoPresenter::IsHeld();
		wsp.fps = m_rtTimePerFrame > 0 ? 10000000.0 / (double)m_rtTimePerFrame : 0.0;
		if (m_pD3D9Ex) {
			m_pD3D9Ex->GetAdapterLUID(m_CurrentAdapter, &wsp.luid);
		}
		m_WinStereo.SetTarget(wsp);

		// The eye images have the size of the swap chain: the stereo display mode (1920x1080, 1280x720) in fullscreen, else the window.
		// The player's rects are for the window, so the video rect is scaled; each eye is then drawn with the same shaders, scaling and
		// overlays as a 2D frame gets, over the whole eye image (no scissor, no gap).
		CSize szEye(m_windowRect.Size());
		const SIZE szTarget = m_WinStereo.GetTargetSize();
		if (szTarget.cx > 0 && szTarget.cy > 0) {
			szEye = szTarget;
		}
		hr = WinStereoEnsureSurfaces(szEye);
		if (SUCCEEDED(hr)) {
			const CSize szWnd(m_windowRect.Size());
			const CRect rEyeWnd(0, 0, szEye.cx, szEye.cy);
			const CRect rEyeVid(MulDiv(rDstVid.left, szEye.cx, szWnd.cx), MulDiv(rDstVid.top, szEye.cy, szWnd.cy),
								MulDiv(rDstVid.right, szEye.cx, szWnd.cx), MulDiv(rDstVid.bottom, szEye.cy, szWnd.cy));
			rSrcPri = rEyeWnd; // the overlays are laid out inside the eye image
			for (int eye = 0; eye < 2; eye++) {
				m_pDevice9->SetRenderTarget(0, m_pWSSurf[eye]);
				m_pDevice9->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);

				hr = RenderVideo(m_pWSSurf[eye], rSrcEye[eye], rEyeVid);

				m_pDevice9->SetRenderTarget(0, m_pWSSurf[eye]);
				// left eye shifted right, right eye shifted left for a positive offset: the subtitle is in front of the screen
				DrawOverlays(eye ? -xSubOffset : xSubOffset, rEyeWnd, rEyeVid, eye, nullptr, true);
				if (!eye && m_ExtraSets.iDisplayStats) {
					DrawStats(); // statistics once, on the left eye
				}
			}

			// the D3D9 back buffer is not shown in this mode, but screenshots read it: it gets the left eye
			m_pDevice9->SetRenderTarget(0, pBackBuffer);
			D3DSURFACE_DESC bbd = {};
			if (SUCCEEDED(pBackBuffer->GetDesc(&bbd))) {
				const RECT rcShot = { 0, 0, (LONG)std::min<UINT>(szWnd.cx, bbd.Width), (LONG)std::min<UINT>(szWnd.cy, bbd.Height) };
				m_pDevice9->StretchRect(m_pWSSurf[0], nullptr, pBackBuffer, &rcShot, D3DTEXF_LINEAR);
			}
		}
	} else {
		// Render the current video frame
		if (bStereo3DTransform) {
			hr = RenderVideo(nullptr, rSrcVid, rDstVid);
		} else {
			hr = RenderVideo(pBackBuffer, rSrcVid, rDstVid);
		}

		// windowed NV3D shows one eye in 2D: the offsets are consumed but not applied
		const int xSubOffset = GetStereoSubtitlesOffset(m_rtNow);
		DrawOverlays((bNV3D || bWinStereoMode) ? 0 : xSubOffset, rSrcPri, rDstVid, 0, nullptr, false); // windowed NV3D / no Windows stereo: the left eye, no depth

		if (bStereo3DTransform) {
			Stereo3DTransform(pBackBuffer, rDstVid);
		}

		if (m_ExtraSets.iDisplayStats) {
			DrawStats();
		}
	}

	m_pDevice9->EndScene();

	bool bDoVSyncInPresent = !m_bCompositionEnabled || !m_ExtraSets.bVSyncInternal;

	LONGLONG PresentWaitTime = 0;

	CComPtr<IDirect3DQuery9> pEventQuery;

	m_pDevice9->CreateQuery(D3DQUERYTYPE_EVENT, &pEventQuery);
	if (pEventQuery) {
		pEventQuery->Issue(D3DISSUE_END);
	}

	if (m_ExtraSets.bFlushGPUBeforeVSync && pEventQuery) {
		LONGLONG llPerf = GetPerfCounter();
		BOOL Data;
		//Sleep(5);
		LONGLONG FlushStartTime = GetPerfCounter();
		while (S_FALSE == pEventQuery->GetData( &Data, sizeof(Data), D3DGETDATA_FLUSH )) {
			if (!m_ExtraSets.bFlushGPUWait) {
				break;
			}
			Sleep(1);
			if (GetPerfCounter() - FlushStartTime > 500000) {
				break;    // timeout after 50 ms
			}
		}
		if (m_ExtraSets.bFlushGPUWait) {
			m_WaitForGPUTime = GetPerfCounter() - llPerf;
		} else {
			m_WaitForGPUTime = 0;
		}
	} else {
		m_WaitForGPUTime = 0;
	}

	if (fAll) {
		m_PaintTime = (GetPerfCounter() - StartPaint);
		expand_range(m_PaintTime, m_PaintTimeMin, m_PaintTimeMax);
	}

	bool bWaited = false;
	HANDLE lockOwner = nullptr;
	if (fAll) {
		// Only sync to refresh when redrawing all
		const LONGLONG llVBlank = GetPerfCounter();
		bool bTest = WaitForVBlank(bWaited, lockOwner);
		if (bWS) {
			CWinStereoPresenter::Perf(CWinStereoPresenter::PerfDraw, (llVBlank - StartPaint) / 10000.0);
			CWinStereoPresenter::Perf(CWinStereoPresenter::PerfVBlank, (GetPerfCounter() - llVBlank) / 10000.0);
		}
		ASSERT(bTest == bDoVSyncInPresent);
		if (!bDoVSyncInPresent) {
			LONGLONG Time = GetPerfCounter();
			OnVBlankFinished(fAll, Time);
			if (m_OrderedPaint) {
				CalculateJitter(Time);
			}
		}
	}

	// Create a device pointer m_pd3dDevice

	// Create a query object
	{
		CComPtr<IDirect3DQuery9> pEventQuery;
		m_pDevice9->CreateQuery(D3DQUERYTYPE_EVENT, &pEventQuery);

		LONGLONG llPerf = GetPerfCounter();
		if (bWS) {
			// the D3D9 swap chain is not presented in this mode: the D3D9Ex device only draws the two eye textures
			WinStereoPresent(m_ExtraSets.bVSync);
			hr = S_OK;
		} else if (m_d3dpp.SwapEffect == D3DSWAPEFFECT_COPY) {
			hr = m_pDevice9Ex ? m_pDevice9Ex->PresentEx(rSrcPri, rDstPri, nullptr, nullptr, 0)
				: m_pDevice9->Present(rSrcPri, rDstPri, nullptr, nullptr);
		} else {
			hr = m_pDevice9Ex ? m_pDevice9Ex->PresentEx(nullptr, nullptr, nullptr, nullptr, 0)
				: m_pDevice9->Present(nullptr, nullptr, nullptr, nullptr);
		}

#ifdef DEBUG_OR_LOG
		if (m_bNV3DDevice && fAll) {
			NV3DLogPace((GetPerfCounter() - llPerf) / 10000.0);
		}
#endif

		// Issue an End event
		if (pEventQuery) {
			pEventQuery->Issue(D3DISSUE_END);
		}

		BOOL Data;

		if (m_ExtraSets.bFlushGPUAfterPresent && pEventQuery) {
			LONGLONG FlushStartTime = GetPerfCounter();
			while (S_FALSE == pEventQuery->GetData( &Data, sizeof(Data), D3DGETDATA_FLUSH )) {
				if (!m_ExtraSets.bFlushGPUWait) {
					break;
				}
				if (GetPerfCounter() - FlushStartTime > 500000) {
					break;    // timeout after 50 ms
				}
			}
		}

		int ScanLine;
		int bInVBlank;
		GetVBlank(ScanLine, bInVBlank, false);

		if (fAll && m_OrderedPaint) {
			m_VBlankEndPresent = ScanLine;
		}

		for (int i = 0; i < 50 && (ScanLine == 0 || bInVBlank); i++) { // to prevent infinite loop
			if (!GetVBlank(ScanLine, bInVBlank, false)) {
				break;
			}
		}

		m_VBlankStartMeasureTime = GetPerfCounter();
		m_VBlankStartMeasure = ScanLine;

		if (fAll && bDoVSyncInPresent) {
			m_PresentWaitTime = (GetPerfCounter() - llPerf) + PresentWaitTime;
		} else {
			m_PresentWaitTime = 0;
		}
		expand_range(m_PresentWaitTime, m_PresentWaitTimeMin, m_PresentWaitTimeMax);
	}

	if (bDoVSyncInPresent) {
		LONGLONG Time = GetPerfCounter();
		if (m_OrderedPaint) {
			CalculateJitter(Time);
		}
		OnVBlankFinished(fAll, Time);
	}

	if (lockOwner) {
		UnlockD3DDevice(lockOwner);
	}

	/*if (!bWaited)
	{
		bWaited = true;
		WaitForVBlank(bWaited);
		TRACE("Double VBlank\n");
		ASSERT(bWaited);
		if (!bDoVSyncInPresent)
		{
			CalculateJitter();
			OnVBlankFinished(fAll);
		}
	}*/

	if (!m_bPendingResetDevice) {
		bool bResetDevice = false;

		if (m_bNV3DDevice && m_d3dpp.Windowed) {
			// borderless NVIDIA 3D: nothing is shown during a mode change or behind the lock screen, but the device stays good
			if ((hr == S_PRESENT_OCCLUDED) != m_bNV3DOccluded) {
				m_bNV3DOccluded = !m_bNV3DOccluded;
				DLog(L"CDX9AllocatorPresenter::Paint() : borderless 3D %s", m_bNV3DOccluded ? L"is hidden" : L"is shown again");
			}
		} else if (hr == S_PRESENT_OCCLUDED && m_bIsFullscreen) {
			// hmm. previous device reset was bad?
			DLog(L"CDX9AllocatorPresenter::Paint() : S_PRESENT_OCCLUDED - need Reset Device");
			bResetDevice = true;
		}

		if (hr == D3DERR_DEVICELOST && CheckDeviceStateCompat(m_pDevice9, m_pDevice9Ex, m_hWndVR ? m_hWndVR : m_hWnd) == D3DERR_DEVICENOTRESET) {
			DLog(L"CDX9AllocatorPresenter::Paint() : D3DERR_DEVICELOST - need Reset Device");
			bResetDevice = true;
		}

		//if (hr == S_PRESENT_MODE_CHANGED)
		//{
		//	DLog(L"Reset Device: D3D Device mode changed");
		//	bResetDevice = true;
		//}

		if (m_bNeedResetDevice) {
			m_bNeedResetDevice = false;
			DLog(L"CDX9AllocatorPresenter::Paint() : Settings Changed - need Reset Device");
			bResetDevice = true;
		}

		if (!bResetDevice) {
			BOOL bCompositionEnabled = FALSE;
			DwmIsCompositionEnabled(&bCompositionEnabled);

			if (bCompositionEnabled != m_bCompositionEnabled) {
				if (m_bIsFullscreen) {
					m_bCompositionEnabled = bCompositionEnabled;
				} else {
					DLog(L"CDX9AllocatorPresenter::Paint() : DWM Composition Changed - need Reset Device");
					bResetDevice = true;
				}
			}
		}

		// Windows stereo needs the D3D9Ex device on the graphics adapter that drives the monitor the player is on (the stereo swap chain is
		// made on that adapter), whatever the user setting: check twice a second
		const bool bWSAdapter = IsWinStereo() && !m_bPreviewMode;
		if (m_ExtraSets.bResetDevice || bWSAdapter) {
			LONGLONG time = GetPerfCounter();
			if (time > m_LastAdapterCheck + (bWSAdapter ? 5000000 : 20000000)) { // check every 2 sec.
				m_LastAdapterCheck = time;
#ifdef _DEBUG
				D3DDEVICE_CREATION_PARAMETERS Parameters;
				if (SUCCEEDED(m_pDevice9->GetCreationParameters(&Parameters))) {
					ASSERT(Parameters.AdapterOrdinal == m_CurrentAdapter);
				}
#endif
				if (m_CurrentAdapter != GetAdapter(m_pD3D9)) {
					DLog(L"CDX9AllocatorPresenter::Paint() : D3D adapter changed - need Reset Device");
					bResetDevice = true;
				}
#ifdef _DEBUG
				else {
					ASSERT(m_pD3D9->GetAdapterMonitor(m_CurrentAdapter) == m_pD3D9->GetAdapterMonitor(GetAdapter(m_pD3D9)));
				}
#endif
			}
		}

		if (bResetDevice) {
			m_bPendingResetDevice = true;
			SendResetRequest();
		}
	}

	if (m_OrderedPaint) {
		--m_OrderedPaint;
	} else {
		//TRACE("UNORDERED PAINT!!!!!!\n");
	}
	return true;
}

// Windows stereo: the two shared eye textures (A8R8G8B8, D3DPOOL_DEFAULT, shared handle) that the D3D11 presenter opens. Made at the size
// of the swap chain; a change of size, a device reset or leaving the mode frees them.
HRESULT CDX9AllocatorPresenter::WinStereoEnsureSurfaces(const CSize& size)
{
	if (!m_pDevice9Ex || size.cx <= 0 || size.cy <= 0) {
		return E_UNEXPECTED;
	}
	if (m_pWSSurf[0] && m_pWSSurf[1] && m_WSSize == size) {
		return S_OK;
	}

	WinStereoReleaseSurfaces();
	HRESULT hr = S_OK;
	for (int eye = 0; eye < 2 && SUCCEEDED(hr); eye++) {
		m_hWSShared[eye] = nullptr; // asks for a shared resource
		hr = m_pDevice9Ex->CreateTexture(size.cx, size.cy, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_pWSTex[eye], &m_hWSShared[eye]);
		if (SUCCEEDED(hr)) {
			hr = m_pWSTex[eye]->GetSurfaceLevel(0, &m_pWSSurf[eye]);
		}
	}
	DLog(L"CDX9AllocatorPresenter::WinStereoEnsureSurfaces() : shared eye textures %dx%d : %s (handles %p %p)", size.cx, size.cy, HR2Str(hr), m_hWSShared[0], m_hWSShared[1]);
	if (FAILED(hr)) {
		WinStereoReleaseSurfaces();
		return hr;
	}
	m_WSSize = size;
	return S_OK;
}

void CDX9AllocatorPresenter::WinStereoReleaseSurfaces()
{
	m_WinStereo.InvalidateTextures();
	for (int eye = 0; eye < 2; eye++) {
		m_pWSSurf[eye].Release();
		m_pWSTex[eye].Release();
		m_hWSShared[eye] = nullptr;
	}
	m_WSSize = CSize(0, 0);
}

// The player's fullscreen is its frame window without a caption that covers the monitor. (D3D exclusive fullscreen is not allowed with
// this mode.) Once the stereo display mode is on, the monitor rect changes under the frame window, so the rect it had when it went
// fullscreen counts as well.
bool CDX9AllocatorPresenter::WinStereoWantsFullscreen()
{
	HWND hRoot = GetAncestor(m_hWnd, GA_ROOT);
	if (!hRoot || m_bIsFullscreen || !IsWindowVisible(hRoot) || IsIconic(hRoot)) {
		return false;
	}
	if ((GetWindowLongPtrW(hRoot, GWL_STYLE) & WS_CAPTION) == WS_CAPTION) {
		return false;
	}

	CRect rw;
	GetWindowRect(hRoot, &rw);
	MONITORINFO mi = { sizeof(mi) };
	if (GetMonitorInfoW(MonitorFromWindow(hRoot, MONITOR_DEFAULTTONEAREST), &mi)
			&& rw.left <= mi.rcMonitor.left && rw.top <= mi.rcMonitor.top && rw.right >= mi.rcMonitor.right && rw.bottom >= mi.rcMonitor.bottom) {
		if (!m_WinStereo.IsFullscreen() || m_rcWSFullscreenRoot.IsRectEmpty()) { // empty: a 3D screen taken over from the last renderer
			m_rcWSFullscreenRoot = rw;
		}
		return true;
	}
	return m_WinStereo.IsFullscreen() && rw == m_rcWSFullscreenRoot;
}

// Waits until the D3D9 GPU work on the eye textures is done (D3D11 reads them through the shared handles without any other sync),
// then lets the presenter copy and show them.
HRESULT CDX9AllocatorPresenter::WinStereoPresent(bool bVSync)
{
	// once a second: frames drawn into the eye textures and the handles they have
	static ULONGLONG s_last = 0;
	static UINT s_frames = 0;
	s_frames++;
	if (GetTickCount64() - s_last >= 1000) {
		s_last = GetTickCount64();
		DLog(L"CDX9AllocatorPresenter diag: WinStereo frames drawn %u, eye textures %dx%d handles %p %p, swap chain target %ldx%ld", s_frames, m_WSSize.cx, m_WSSize.cy, m_hWSShared[0], m_hWSShared[1],
			 m_WinStereo.GetTargetSize().cx, m_WinStereo.GetTargetSize().cy);
		s_frames = 0;
	}
	CComPtr<IDirect3DQuery9> pQuery;
	if (SUCCEEDED(m_pDevice9->CreateQuery(D3DQUERYTYPE_EVENT, &pQuery)) && pQuery) {
		pQuery->Issue(D3DISSUE_END);
		const LONGLONG llStart = GetPerfCounter();
		BOOL Data;
		while (S_FALSE == pQuery->GetData(&Data, sizeof(Data), D3DGETDATA_FLUSH)) {
			if (GetPerfCounter() - llStart > 500000) { // 50 ms
				break;
			}
			Sleep(0);
		}
		CWinStereoPresenter::Perf(CWinStereoPresenter::PerfGpu9, (GetPerfCounter() - llStart) / 10000.0);
	}
	return m_WinStereo.Present(m_hWSShared[0], m_hWSShared[1], bVSync);
}

double CDX9AllocatorPresenter::GetFrameTime()
{
	if (m_DetectedLock) {
		return m_DetectedFrameTime;
	}

	return m_rtTimePerFrame / 10000000.0;
}

double CDX9AllocatorPresenter::GetFrameRate()
{
	if (m_DetectedLock) {
		return m_DetectedFrameRate;
	}

	return m_rtTimePerFrame ? (10000000.0 / m_rtTimePerFrame) : 0;
}

void CDX9AllocatorPresenter::SendResetRequest()
{
	if (!m_bDeviceResetRequested) {
		m_bDeviceResetRequested = true;
		AfxGetApp()->m_pMainWnd->PostMessage(WM_RESET_DEVICE);
	}
}

STDMETHODIMP_(bool) CDX9AllocatorPresenter::ResizeDevice()
{
	DLog(L"CDX9AllocatorPresenter::ResizeDevice()");

	ASSERT(m_MainThreadId == GetCurrentThreadId());

	if (FAILED(ResetD3D9Device())) {
		DLog(L"CDX9AllocatorPresenter::ResizeDevice() - ResetD3D9Device() FAILED, send reset request");

		m_bPendingResetDevice = true;
		SendResetRequest();
	}

	m_bResizingDevice = false;
	Paint(false);

	return true;
}

STDMETHODIMP_(bool) CDX9AllocatorPresenter::ResetDevice()
{
	DLog(L"CDX9AllocatorPresenter::ResetDevice()");

	ASSERT(m_MainThreadId == GetCurrentThreadId());

	// NV3D mode: a working plain fullscreen device must not be re-created. Its old instance stays alive while
	// resources still reference it and keeps exclusive mode, so the new CreateDevice fails with D3DERR_DEVICELOST.
	if (IsPlainD3D9Mode() && m_pDevice9 && m_bNV3DDevice && m_pDevice9->TestCooperativeLevel() == D3D_OK) {
		bool bDeviceIsFullscreen = false;
		CComPtr<IDirect3DSwapChain9> pSwapChain;
		D3DPRESENT_PARAMETERS pp = {};
		if (SUCCEEDED(m_pDevice9->GetSwapChain(0, &pSwapChain)) && SUCCEEDED(pSwapChain->GetPresentParameters(&pp))) {
			bDeviceIsFullscreen = !pp.Windowed;
			if (pp.Windowed && NV3DBorderless() && pp.hDeviceWindow == m_hWnd) {
				// borderless: fine as long as it still has the size of the display mode
				D3DDISPLAYMODE dm = {};
				bDeviceIsFullscreen = SUCCEEDED(m_pD3D9->GetAdapterDisplayMode(m_CurrentAdapter, &dm)) && dm.Width == pp.BackBufferWidth && dm.Height == pp.BackBufferHeight;
			}
		}
		if (bDeviceIsFullscreen) {
			DLog(L"CDX9AllocatorPresenter::ResetDevice() - plain fullscreen device is fine, keep it");
			m_bDeviceResetRequested = false;
			m_bPendingResetDevice = false;
			return true;
		}
	}

	DeleteSurfaces();

	HRESULT hr;
	CString Error;
	if (FAILED(hr = CreateDevice(Error)) || FAILED(hr = AllocSurfaces())) {
#ifdef DEBUG_OR_LOG
		Error += GetWindowsErrorMessage(hr, nullptr);
		DLog(L"CDX9AllocatorPresenter::ResetDevice() - Error:\n%s", Error);
#endif
		m_bDeviceResetRequested = false;
		// keep Paint() away from the missing device; it sends a new reset request
		m_bPendingResetDevice = IsPlainD3D9Mode();
		return false;
	}
	m_bDeviceResetRequested = false;
	m_bPendingResetDevice = false;

	return true;
}

STDMETHODIMP_(bool) CDX9AllocatorPresenter::DisplayChange()
{
	DLog(L"CDX9AllocatorPresenter::DisplayChange()");

	ASSERT(m_MainThreadId == GetCurrentThreadId());

	CComPtr<IDirect3D9>   pD3D;
	CComPtr<IDirect3D9Ex> pD3DEx;

	// create the same kind of D3D9 object as CreateDevice() (plain for NV3D mode, 9Ex otherwise)
	if (SUCCEEDED(CreateD3D9Interfaces(IsPlainD3D9Mode() && !NV3DBorderless(), pD3D, pD3DEx))) {
		const UINT adapterCount = pD3D->GetAdapterCount();
		if (adapterCount != m_AdapterCount) {
			m_AdapterCount = adapterCount;
			m_pD3D9Ex = pD3DEx;
			m_pD3D9 = pD3D;
		}
	}

	if (FAILED(ResetD3D9Device())) {
		DLog(L"CDX9AllocatorPresenter::DisplayChange() - ResetD3D9Device() FAILED, send reset request");

		m_bPendingResetDevice = true;
		SendResetRequest();
	}

	m_bDisplayChanged = true;

	return true;
}

STDMETHODIMP_(void) CDX9AllocatorPresenter::ResetStats()
{
	CAutoLock cRenderLock(&m_RenderLock);

	LONGLONG Time = GetPerfCounter();

	m_PaintTime = 0;
	m_PaintTimeMin = 0;
	m_PaintTimeMax = 0;

	m_RasterStatusWaitTime = 0;
	m_RasterStatusWaitTimeMin = 0;
	m_RasterStatusWaitTimeMax = 0;

	m_MinSyncOffset = 0;
	m_MaxSyncOffset = 0;
	m_fSyncOffsetAvr = 0;
	m_fSyncOffsetStdDev = 0;

	CalculateJitter(Time);
}

STDMETHODIMP_(void) CDX9AllocatorPresenter::SetPosition(RECT w, RECT v)
{
	const auto bWindowSizeChanged = m_windowRect.Size() != CRect(w).Size();

	__super::SetPosition(w, v);

	if (m_hWndVR) {
		SetWindowPos(m_hWndVR, nullptr, m_windowRect.left, m_windowRect.top, m_windowRect.Width(), m_windowRect.Height(), SWP_NOZORDER | SWP_NOACTIVATE);
	}

	if (bWindowSizeChanged && !m_bIsFullscreen && m_d3dpp.SwapEffect != D3DSWAPEFFECT_COPY) {
		m_bResizingDevice = true;
		AfxGetApp()->m_pMainWnd->PostMessage(WM_RESIZE_DEVICE);
	}

	if (bWindowSizeChanged) {
		m_bFont3DUpdate = true; // do not set "false" here
	}
}

// Takes the new 3D state under the render lock. Entering or leaving the NV3D transform needs the other kind of D3D9 device,
// so a device re-creation is requested then.
// MPC-3D: the arrow pointer as a premultiplied texture in the convention of AlphaBlt (alpha 0 = opaque, 255 = transparent), at the
// pointer size of the window's DPI. Drawn on black and on white to recover its alpha.
HRESULT CDX9AllocatorPresenter::CreatePointerTexture()
{
	m_pPointerTexture.Release();

	UINT dpi = 96;
	using PFN_GetDpiForWindow = UINT(WINAPI*)(HWND);
	static const auto pfnGetDpiForWindow = (PFN_GetDpiForWindow)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
	if (pfnGetDpiForWindow && m_hWnd) {
		dpi = std::max(96u, pfnGetDpiForWindow(m_hWnd));
	}
	const int size = MulDiv(32, dpi, 96);

	HCURSOR hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
	ICONINFO ii = {};
	CPoint hot(0, 0);
	if (::GetIconInfo(hCursor, &ii)) {
		BITMAP bm = {};
		if (::GetObjectW(ii.hbmMask, sizeof(bm), &bm) && bm.bmWidth > 0) {
			hot.x = MulDiv(ii.xHotspot, size, bm.bmWidth);
			hot.y = MulDiv(ii.yHotspot, size, bm.bmWidth); // the mask of a monochrome pointer is twice as high: use the width
		}
		if (ii.hbmMask) { ::DeleteObject(ii.hbmMask); }
		if (ii.hbmColor) { ::DeleteObject(ii.hbmColor); }
	}

	// draw on black and on white
	BITMAPINFO bmi = {};
	bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = size;
	bmi.bmiHeader.biHeight = -size; // top-down
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	HDC hdc = ::CreateCompatibleDC(nullptr);
	if (!hdc) {
		return E_FAIL;
	}
	DWORD* pBits[2] = {};
	HBITMAP hbm[2] = {};
	for (int i = 0; i < 2; i++) {
		hbm[i] = ::CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void**)&pBits[i], nullptr, 0);
		if (!hbm[i] || !pBits[i]) {
			if (hbm[0]) { ::DeleteObject(hbm[0]); }
			if (hbm[1]) { ::DeleteObject(hbm[1]); }
			::DeleteDC(hdc);
			return E_FAIL;
		}
		std::fill_n(pBits[i], size * size, i ? 0x00FFFFFFu : 0x00000000u);
		HGDIOBJ old = ::SelectObject(hdc, hbm[i]);
		::DrawIconEx(hdc, 0, 0, hCursor, size, size, 0, nullptr, DI_NORMAL);
		::GdiFlush();
		::SelectObject(hdc, old);
	}

	HRESULT hr = m_pDevice9->CreateTexture(size, size, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_pPointerTexture, nullptr);
	if (SUCCEEDED(hr)) {
		D3DLOCKED_RECT lr;
		hr = m_pPointerTexture->LockRect(0, &lr, nullptr, D3DLOCK_DISCARD);
		if (SUCCEEDED(hr)) {
			for (int y = 0; y < size; y++) {
				DWORD* dst = (DWORD*)((BYTE*)lr.pBits + y * lr.Pitch);
				for (int x = 0; x < size; x++) {
					const DWORD b = pBits[0][y * size + x];  // on black: colour * opacity
					const DWORD w = pBits[1][y * size + x];  // on white: colour * opacity + 255 * (1 - opacity)
					const int transparency = std::clamp(int((w >> 8) & 0xFF) - int((b >> 8) & 0xFF), 0, 255); // green channel
					dst[x] = (DWORD(transparency) << 24) | (b & 0x00FFFFFF);
				}
			}
			m_pPointerTexture->UnlockRect(0);
		}
	}
	if (FAILED(hr)) {
		m_pPointerTexture.Release();
	}

	::DeleteObject(hbm[0]);
	::DeleteObject(hbm[1]);
	::DeleteDC(hdc);

	m_szPointer.SetSize(size, size);
	m_ptPointerHot = hot;
	return hr;
}

// MPC-3D: the pointer at Stereo3DSettings::ptPointer (window pixels) mapped into rcWnd, the window rect of one eye (a half of the
// window when side by side / top-bottom): squeezed like the eye, so the TV stretches it back to its normal shape.
void CDX9AllocatorPresenter::DrawPointer(const CRect& rcWnd)
{
	const CSize szWnd = m_Stereo3DSets.iOsdSplit == STEREO3D_OSDSPLIT_FP ? rcWnd.Size() : m_windowRect.Size(); // (FP: the pointer is in the first eye)
	if (szWnd.cx <= 0 || szWnd.cy <= 0 || rcWnd.IsRectEmpty()) {
		return;
	}
	if (!m_pPointerTexture && FAILED(CreatePointerTexture())) {
		return;
	}

	const POINT pt = m_Stereo3DSets.ptPointer;
	const int left = rcWnd.left + MulDiv(pt.x - m_ptPointerHot.x, rcWnd.Width(), szWnd.cx);
	const int top  = rcWnd.top + MulDiv(pt.y - m_ptPointerHot.y, rcWnd.Height(), szWnd.cy);
	CRect rcDst(left, top, left + MulDiv(m_szPointer.cx, rcWnd.Width(), szWnd.cx), top + MulDiv(m_szPointer.cy, rcWnd.Height(), szWnd.cy));
	CRect rcSrc(CPoint(0, 0), m_szPointer);

	// keep it inside the eye: a pointer at the right edge of the left half must not show at the left edge of the right eye
	CRect rcClip;
	if (!rcClip.IntersectRect(rcDst, rcWnd)) {
		return;
	}
	if (rcClip != rcDst) {
		rcSrc.left   += MulDiv(rcClip.left - rcDst.left, m_szPointer.cx, rcDst.Width());
		rcSrc.right  -= MulDiv(rcDst.right - rcClip.right, m_szPointer.cx, rcDst.Width());
		rcSrc.top    += MulDiv(rcClip.top - rcDst.top, m_szPointer.cy, rcDst.Height());
		rcSrc.bottom -= MulDiv(rcDst.bottom - rcClip.bottom, m_szPointer.cy, rcDst.Height());
		rcDst = rcClip;
	}
	AlphaBlt(rcSrc, rcDst, m_pPointerTexture);
}

STDMETHODIMP_(void) CDX9AllocatorPresenter::SetStereo3DSettings(Stereo3DSettings* pStereo3DSets)
{
	if (pStereo3DSets) {
		CAutoLock cRenderLock(&m_RenderLock);

		const bool bWasPlain = IsPlainD3D9Mode();
		const bool bWasWinStereo = IsWinStereo();
		__super::SetStereo3DSettings(pStereo3DSets);

		// entering / leaving Windows stereo: the windows and the DXGI side come and go (leaving gives the display mode back). Needs no new
		// D3D9 device. This runs on the UI thread, like CreateDevice().
		if (bWasWinStereo != IsWinStereo() && m_pDevice9) {
			DLog(L"CDX9AllocatorPresenter::SetStereo3DSettings() : Windows stereo %s", IsWinStereo() ? L"on" : L"off");
			if (IsWinStereo() && !m_bPreviewMode && m_pDevice9Ex) {
				m_WinStereo.Create(m_hWnd);
			} else {
				WinStereoReleaseSurfaces();
				m_WinStereo.Destroy();
			}
		}

		// switching into/out of STEREO3D_TopBottom_to_NV3D needs another D3D9 object type, so the device must be
		// fully re-created. WM_RESET_DEVICE -> ResetDevice() -> CreateDevice() does it (it sees the mode mismatch).
		if (bWasPlain != IsPlainD3D9Mode() && m_pDevice9) {
			DLog(L"CDX9AllocatorPresenter::SetStereo3DSettings() : NV3D mode changed - need re-create the device");
			m_bPendingResetDevice = true;
			SendResetRequest();
		}
	}
}

STDMETHODIMP_(void) CDX9AllocatorPresenter::SetExtraSettings(ExtraRendererSettings* pExtraSets)
{
	if (pExtraSets) {
		CAutoLock cRenderLock(&m_RenderLock);

		if (m_pDevice9) {
			if ((!m_bIsFullscreen && pExtraSets->bVSync != m_ExtraSets.bVSync)
				|| (!m_bIsFullscreen && pExtraSets->iPresentMode != m_ExtraSets.iPresentMode)
				|| pExtraSets->b10BitOutput != m_ExtraSets.b10BitOutput
				|| pExtraSets->iSurfaceFormat != m_ExtraSets.iSurfaceFormat) {
				m_bNeedResetDevice = true;
			}

			m_bNeedCreateWindow = (!m_bPreviewMode && !m_bIsFullscreen && pExtraSets->iPresentMode != m_ExtraSets.iPresentMode);
		}

		m_ExtraSets = *pExtraSets;
		m_nSurfaces = std::clamp(m_ExtraSets.nEVRBuffers, 2, MAX_VIDEO_SURFACES);
	}
}

void CDX9AllocatorPresenter::DrawStats()
{
	int iDetailedStats = 2;
	switch (m_ExtraSets.iDisplayStats) {
		case 1:
			iDetailedStats = 2;
			break;
		case 2:
			iDetailedStats = 1;
			break;
		case 3:
			iDetailedStats = 0;
			break;
	}

	const LONGLONG llMaxJitter     = m_MaxJitter;
	const LONGLONG llMinJitter     = m_MinJitter;
	const LONGLONG llMaxSyncOffset = m_MaxSyncOffset;
	const LONGLONG llMinSyncOffset = m_MinSyncOffset;

	if (m_bFont3DUpdate) {
		const UINT fontH = std::max(m_windowRect.Height() / 35, 6); // must be equal to 5 or more
		const UINT fontW = std::max(m_windowRect.Width() / 130, 4); // 0 = auto
		const UINT fontFlags = (m_rcMonitor.Width() - m_windowRect.Width() > 100) ? 0 : D3DFONT_BOLD;

		HRESULT hr2 = m_Font3D.CreateFontBitmap(L"Lucida Console", fontH, fontW, fontFlags);
		DLogIf(FAILED(hr2), L"m_Font3D font creation failed with error %s", HR2Str(hr2));

		m_bFont3DUpdate = false;
	}

	if (!m_pLine && m_pfD3DXCreateLine) {
		m_pfD3DXCreateLine(m_pDevice9, &m_pLine);
	}

	{
		CString strText;
		strText.Preallocate(1200);

		if (iDetailedStats > 1) {
			double rtMS, rtFPS;
			rtMS = rtFPS = 0.0;
			if (m_rtTimePerFrame) {
				rtMS  = double(m_rtTimePerFrame) / 10000.0;
				rtFPS = 10000000.0 / (double)(m_rtTimePerFrame);
			}

			if (g_nFrameType != PICT_NONE) {
				strText.Format(L"Frame rate   : %7.03f   (%7.3f ms = %.03f, %s)   (%7.3f ms = %.03f%s, %2.03f StdDev)  Clock: %1.4f %%",
					m_fAvrFps,
					rtMS,
					rtFPS,
					g_nFrameType == PICT_FRAME ? L"P" : L"I",
					GetFrameTime() * 1000.0,
					GetFrameRate(),
					m_DetectedLock ? L" L" : L"",
					m_DetectedFrameTimeStdDev / 10000.0,
					m_ModeratedTimeSpeed*100.0);
			} else {
				strText.Format(L"Frame rate   : %7.03f   (%7.3f ms = %.03f)   (%7.3f ms = %.03f%s, %2.03f StdDev)  Clock: %1.4f %%",
					m_fAvrFps,
					rtMS,
					rtFPS,
					GetFrameTime() * 1000.0,
					GetFrameRate(),
					m_DetectedLock ? L" L" : L"",
					m_DetectedFrameTimeStdDev / 10000.0,
					m_ModeratedTimeSpeed*100.0);
			}
		} else {
			strText.Format(L"Frame rate   : %7.03f   (%.03f%s)",
				m_fAvrFps,
				GetFrameRate(),
				m_DetectedLock ? L" L" : L"");
		}

		if (g_nFrameType != PICT_NONE) {
			strText.AppendFormat(L"\nFrame type   : %s",
							g_nFrameType == PICT_FRAME ? L"Progressive" :
							g_nFrameType == PICT_BOTTOM_FIELD ? L"Interlaced : Bottom field first" :
							L"Interlaced : Top field first");
		}

		if (iDetailedStats > 1) {
			strText.Append(L"\nSettings     :");

			if (m_bIsFullscreen) {
				strText += L" FS";
			}

			switch (m_d3dpp.SwapEffect) {
				case D3DSWAPEFFECT_COPY   : strText += L" Copy";   break;
				case D3DSWAPEFFECT_FLIP   : strText += L" Flip";   break;
				case D3DSWAPEFFECT_FLIPEX : strText += L" FlipEx"; break;
			}

			if (!m_bCompositionEnabled) {
				strText += L" DisDC";
			}

			if (m_ExtraSets.bVSync) {
				strText += L" VSync";
			}
			if (m_ExtraSets.bVSyncInternal) {
				strText += m_ExtraSets.bVSync ? L"+Internal" : L" IntVSync";
			}

			if (m_ExtraSets.bFlushGPUBeforeVSync) {
				strText += L" GPUFlushBV";
			}
			if (m_ExtraSets.bFlushGPUAfterPresent) {
				strText += L" GPUFlushAP";
			}
			if (m_ExtraSets.bFlushGPUWait) {
				strText += L" GPUFlushWt";
			}

			if (m_ExtraSets.bEVRFrameTimeCorrection) {
				strText += L" FTC";
			}
			if (m_ExtraSets.iEVROutputRange == 0) {
				strText += L" 0-255";
			} else if (m_ExtraSets.iEVROutputRange == 1) {
				strText += L" 16-235";
			}

			strText.AppendFormat(L"\nInput format : %s", m_strInputFmt);

			strText.Append(L"\nSurface fmts | Mixer output  | Processing    | Backbuffer/Display |");
			ASSERT(m_BackbufferFmt == m_DisplayFmt);
			strText.AppendFormat(L"\n             | %-13s | %-13s | %-18s |"
				, m_strMixerOutputFmt
				, m_strProcessingFmt
				, m_strBackbufferFmt);

			strText.AppendFormat(L"\nRefresh rate : %.05f Hz (%.3f Hz)    SL: %4d    Last Duration: %8.4f    Corrected Frame Time: %s",
				m_DetectedRefreshRate,
				m_dRefreshRate,
				int(m_DetectedScanlinesPerFrame + 0.5),
				double(m_LastFrameDuration) / 10000.0,
				m_bCorrectedFrameTime ? L"Yes" : L"No");
		}

		if (m_bSyncStatsAvailable) {
			if (iDetailedStats > 1) {
				strText.AppendFormat(L"\nSync offset  : Min = %+8.3f ms, Max = %+8.3f ms, StdDev = %7.3f ms, Avr = %7.3f ms, Mode = %d", (double(llMinSyncOffset)/10000.0), (double(llMaxSyncOffset)/10000.0), m_fSyncOffsetStdDev/10000.0, m_fSyncOffsetAvr/10000.0, m_VSyncMode);
			} else {
				strText.AppendFormat(L"\nSync offset  : Mode = %d", m_VSyncMode);
			}
		}

		if (iDetailedStats > 1) {
			strText.AppendFormat(L"\nJitter       : Min = %+8.3f ms, Max = %+8.3f ms, StdDev = %7.3f ms", (double(llMinJitter)/10000.0), (double(llMaxJitter)/10000.0), m_fJitterStdDev/10000.0);
		}

		if (m_pSubPicAllocator && m_pSubPicProvider && iDetailedStats > 1) {
			CDX9SubPicAllocator *pAlloc = (CDX9SubPicAllocator *)m_pSubPicAllocator.p;
			int nFree = 0;
			int nAlloc = 0;
			int nSubPic = 0;
			REFERENCE_TIME QueueStart = 0;
			REFERENCE_TIME QueueEnd = 0;

			if (m_pSubPicQueue) {
				REFERENCE_TIME QueueNow = 0;
				m_pSubPicQueue->GetStats(nSubPic, QueueNow, QueueStart, QueueEnd);

				if (QueueStart) {
					QueueStart -= QueueNow;
				}

				if (QueueEnd) {
					QueueEnd -= QueueNow;
				}
			}

			pAlloc->GetStats(nFree, nAlloc);
			strText.AppendFormat(L"\nSubtitles    : Free %d     Allocated %d     Buffered %d     QueueStart %7.3f     QueueEnd %7.3f", nFree, nAlloc, nSubPic, (double(QueueStart)/10000000.0), (double(QueueEnd)/10000000.0));
		}

		if (m_ExtraSets.bVSyncInternal) {
			if (iDetailedStats > 1) {
				if (m_VBlankEndPresent == -100000) {
					strText.AppendFormat(L"\nVBlank Wait  : Start %4d   End %4d   Wait %7.3f ms   Lock %7.3f ms   Offset %4d   Max %4d", m_VBlankStartWait, m_VBlankEndWait, (double(m_VBlankWaitTime)/10000.0), (double(m_VBlankLockTime)/10000.0), m_VBlankMin, m_VBlankMax - m_VBlankMin);
				} else {
					strText.AppendFormat(L"\nVBlank Wait  : Start %4d   End %4d   Wait %7.3f ms   Lock %7.3f ms   Offset %4d   Max %4d   EndPresent %4d", m_VBlankStartWait, m_VBlankEndWait, (double(m_VBlankWaitTime)/10000.0), (double(m_VBlankLockTime)/10000.0), m_VBlankMin, m_VBlankMax - m_VBlankMin, m_VBlankEndPresent);
				}
			} else {
				if (m_VBlankEndPresent == -100000) {
					strText.AppendFormat(L"\nVBlank Wait  : Start %4d   End %4d", m_VBlankStartWait, m_VBlankEndWait);
				} else {
					strText.AppendFormat(L"\nVBlank Wait  : Start %4d   End %4d   EP %4d", m_VBlankStartWait, m_VBlankEndWait, m_VBlankEndPresent);
				}
			}
		}

		bool bDoVSyncInPresent = !m_bCompositionEnabled || !m_ExtraSets.bVSyncInternal;
		if (iDetailedStats > 1 && bDoVSyncInPresent) {
			strText.AppendFormat(L"\nPresent Wait : Wait %7.3f ms   Min %7.3f ms   Max %7.3f ms", (double(m_PresentWaitTime)/10000.0), (double(m_PresentWaitTimeMin)/10000.0), (double(m_PresentWaitTimeMax)/10000.0));
		}

		if (iDetailedStats > 1) {
			if (m_WaitForGPUTime) {
				strText.AppendFormat(L"\nPaint Time   : Draw %7.3f ms   Min %7.3f ms   Max %7.3f ms   GPU %7.3f ms", (double(m_PaintTime-m_WaitForGPUTime)/10000.0), (double(m_PaintTimeMin)/10000.0), (double(m_PaintTimeMax)/10000.0), (double(m_WaitForGPUTime)/10000.0));
			} else {
				strText.AppendFormat(L"\nPaint Time   : Draw %7.3f ms   Min %7.3f ms   Max %7.3f ms", (double(m_PaintTime-m_WaitForGPUTime)/10000.0), (double(m_PaintTimeMin)/10000.0), (double(m_PaintTimeMax)/10000.0));
			}
		} else {
			if (m_WaitForGPUTime) {
				strText.AppendFormat(L"\nPaint Time   : Draw %7.3f ms   GPU %7.3f ms", (double(m_PaintTime - m_WaitForGPUTime)/10000.0), (double(m_WaitForGPUTime)/10000.0));
			} else {
				strText.AppendFormat(L"\nPaint Time   : Draw %7.3f ms", (double(m_PaintTime - m_WaitForGPUTime)/10000.0));
			}
		}

		if (iDetailedStats > 1 && m_ExtraSets.bVSyncInternal) {
			strText.AppendFormat(L"\nRaster Status: Wait %7.3f ms   Min %7.3f ms   Max %7.3f ms", (double(m_RasterStatusWaitTime)/10000.0), (double(m_RasterStatusWaitTimeMin)/10000.0), (double(m_RasterStatusWaitTimeMax)/10000.0));
		}

		if (iDetailedStats > 1) {
			strText.AppendFormat(L"\nBuffering    : Buffered %3d    Free %3u    Current Surface %3u", m_nUsedBuffer, m_nSurfaces - m_nUsedBuffer, m_iCurSurface);
		} else {
			strText.AppendFormat(L"\nBuffered     : %3d", m_nUsedBuffer);
		}

		if (iDetailedStats > 1) {
			if (m_pVideoTextures[0] || m_pVideoSurfaces[0]) {
				D3DSURFACE_DESC desc = {};
				if (m_pVideoTextures[0]) {
					m_pVideoTextures[0]->GetLevelDesc(0, &desc);
				} else if (m_pVideoSurfaces[0]) {
					m_pVideoSurfaces[0]->GetDesc(&desc);
				}

				if (desc.Width != (UINT)m_nativeVideoSize.cx || desc.Height != (UINT)m_nativeVideoSize.cy) {
					strText.AppendFormat(L"\nTexture size : %u x %u", desc.Width, desc.Height);
				}
			}

			if (m_Decoder.GetLength()) {
				strText.Append(L"\nDecoder      : " + m_Decoder + L", " + DXVAState::GetDescription());
			}

			if (m_D3D9Device.GetLength()) {
				strText.Append(L"\nRender device: " + m_D3D9Device);
			}

			if (m_MonitorName.GetLength()) {
				strText.AppendFormat(L"\nMonitor      : %s, Native resolution %ux%u", m_MonitorName, m_nMonitorHorRes, m_nMonitorVerRes);
			}

			strText.AppendFormat(L"\nVideo size   : %d x %d (%d:%d)", m_nativeVideoSize.cx, m_nativeVideoSize.cy, m_aspectRatio.cx, m_aspectRatio.cy);
			CSize videoSize = m_videoRect.Size();
			if (m_nativeVideoSize != videoSize) {
				strText.AppendFormat(L" -> %d x %d", videoSize.cx, videoSize.cy);
				if (m_wsResizer) {
					strText.AppendFormat(L" %s", m_wsResizer);
					if (m_wsResizer2) {
						strText.AppendFormat(L":X + %s:Y", m_wsResizer2);
					}
				}
			}

			if (m_wsCorrection || m_strFinalPass.GetLength()) {
				strText.Append(L"\nProcessing   : ");
				if (m_wsCorrection) {
					strText.Append(m_wsCorrection);
				}
				if (m_strFinalPass.GetLength()) {
					if (m_wsCorrection) {
						strText.Append(L", ");
					}
					strText.Append(m_strFinalPass);
				}
			}

			{
				strText.AppendFormat(L"\nPerformance  : CPU:%3d%%", m_CPUUsage.GetUsage());

				if (m_GPUUsage.GetType() != CGPUUsage::UNKNOWN_GPU) {
					CGPUUsage::statistic gpu_statistic;
					m_GPUUsage.GetUsage(gpu_statistic);

					if (m_GPUUsage.IsUseStatistics() || m_GPUUsage.GetType() != CGPUUsage::INTEL_GPU) {
						strText.AppendFormat(L", GPU:%3u%%", gpu_statistic.gpu);
					}

					if (gpu_statistic.clock) {
						strText.AppendFormat(L" (%4u MHz)", gpu_statistic.clock);
					}

					if (gpu_statistic.bUseDecode) {
						if (gpu_statistic.bUseProcessing) {
							strText.AppendFormat(L", Video Decode/Processing:%3u%%/%3u%%", gpu_statistic.decode, gpu_statistic.processing);
						} else {
							strText.AppendFormat(L", Video Decode:%3u%%", gpu_statistic.decode);
						}
					}

					if (gpu_statistic.memUsageTotal) {
						strText.AppendFormat(L", GPU Memory:%4llu/%llu MB", gpu_statistic.memUsageTotal, gpu_statistic.memUsageCurrent);
					}
				}

				if (const size_t mem_usage = m_MemUsage.GetUsage()) {
					strText.AppendFormat(L", Memory:%4zu MB", mem_usage);
				}
			}
		}

		if (iDetailedStats && !m_pfD3DXCreateLine) {
			strText.Append(L"\nERROR: The file d3dx9_43.dll is not loaded, so the graph will not be drawn.");
		}

		m_Font3D.Draw2DText(42, 42, D3DCOLOR_XRGB(0, 0, 0), strText);
		m_Font3D.Draw2DText(40, 40, D3DCOLOR_XRGB(255, 204, 0), strText);
	}

	if (iDetailedStats && m_pLine) {
		D3DXVECTOR2 Points[NB_JITTER];

		const int defwidth  = 810;
		const int defheight = 300;

		const float ScaleX = m_windowRect.Width() / 1920.0f;
		const float ScaleY = m_windowRect.Height() / 1080.0f;

		const float DrawWidth = defwidth * ScaleX;
		const float DrawHeight = defheight * ScaleY;
		const float StartX = m_windowRect.Width() - (DrawWidth + 20 * ScaleX);
		const float StartY = m_windowRect.Height() - (DrawHeight + 20 * ScaleX);
		const float StepX = DrawWidth / NB_JITTER;
		const float StepY = DrawHeight / 24.0f;
		const D3DCOLOR rectColor = D3DCOLOR_ARGB(80, 0, 0, 0);

		DrawRect(rectColor, CRect(StartX, StartY, StartX + DrawWidth, StartY + DrawHeight));

		m_pLine->SetWidth(2.5f * ScaleX);
		m_pLine->SetAntialias(TRUE);
		m_pLine->Begin();

		// draw grid lines
		for (unsigned i = 1; i < 24; ++i) {
			Points[0].x = StartX;
			Points[0].y = StartY + i * StepY;
			Points[1].y = Points[0].y;

			float lineLength;
			if ((i - 1) % 4) {
				lineLength = 0.07f;
			} else if (i == 13) {
				lineLength = 1.0f;
			} else {
				lineLength = 0.93f;
			}
			Points[1].x = StartX + DrawWidth * lineLength;
			m_pLine->Draw(Points, 2, D3DCOLOR_XRGB(100, 100, 255));
		}

		// draw jitter curve
		if (m_rtTimePerFrame) {
			for (unsigned i = 0; i < NB_JITTER; i++) {
				unsigned index = (m_nNextJitter + 1 + i) % NB_JITTER;
				float jitter = float(m_Jitters[index] - m_iJitterMean);

				Points[i].x = StartX + i * StepX;
				Points[i].y = StartY + (jitter * ScaleY / 5000.0f + DrawHeight / 2.0f);
			}
			m_pLine->Draw(Points, NB_JITTER, D3DCOLOR_XRGB(255, 100, 100));

			if (m_bSyncStatsAvailable) {
				// draw sync offset
				for (unsigned i = 0; i < NB_JITTER; i++) {
					unsigned index = (m_nNextSyncOffset + 1 + i) % NB_JITTER;
					Points[i].x = StartX + i * StepX;
					Points[i].y = StartY + (m_llSyncOffsets[index] * ScaleY / 5000.0f + DrawHeight / 2.0f);
				}
				m_pLine->Draw(Points, NB_JITTER, D3DCOLOR_XRGB(100, 200, 100));
			}
		}
		m_pLine->End();
	}
}

STDMETHODIMP CDX9AllocatorPresenter::GetDIB(BYTE* lpDib, DWORD* size)
{
	CheckPointer(size, E_POINTER);

	CSize framesize = GetVideoSize();
	const CSize dar = GetVideoSizeAR();
	const int rotation = GetRotation();

	if (dar.cx > 0 && dar.cy > 0) {
		framesize.cx = MulDiv(framesize.cy, dar.cx, dar.cy);
	}
	if (rotation == 90 || rotation == 270) {
		std::swap(framesize.cx, framesize.cy);
	}

	const DWORD required = sizeof(BITMAPINFOHEADER) + (framesize.cx * framesize.cy * 4);
	if (!lpDib) {
		*size = required;
		return S_OK;
	}
	if (*size < required) {
		return E_OUTOFMEMORY;
	}
	*size = required;

	CAutoLock lock(&m_RenderLock);

	HRESULT hr;
	CComPtr<IDirect3DSurface9> pRGB32Surface;
	if (FAILED(hr = m_pDevice9->CreateRenderTarget(framesize.cx, framesize.cy, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, TRUE, &pRGB32Surface, nullptr))) {
		return hr;
	}

	CComPtr<IDirect3DTexture9> pVideoTexture = m_pVideoTextures[m_iCurSurface];
	if (m_pPSCorrection) {
		D3DSURFACE_DESC videoDesc;
		m_pVideoTextures[m_iCurSurface]->GetLevelDesc(0, &videoDesc);

		const float fConstData[4] = { 1.0f / videoDesc.Width, 1.0f / videoDesc.Height, 0, 0 };
		hr = m_pDevice9->SetPixelShaderConstantF(0, fConstData, 1);

		CComPtr<IDirect3DSurface9> pTemporarySurface;
		hr = m_pFrameTextures[0]->GetSurfaceLevel(0, &pTemporarySurface);
		hr = m_pDevice9->SetRenderTarget(0, pTemporarySurface);
		hr = m_pDevice9->SetPixelShader(m_pPSCorrection);
		TextureCopy(m_pVideoTextures[m_iCurSurface]);
		pVideoTexture = m_pFrameTextures[0];
	}

	D3DLOCKED_RECT r = {};
	if (FAILED(hr = m_pDevice9->SetRenderTarget(0, pRGB32Surface))
			|| FAILED(hr = Resize(pVideoTexture, { CPoint(0, 0), m_nativeVideoSize }, { CPoint(0, 0), framesize }))
			|| FAILED(hr = pRGB32Surface->LockRect(&r, nullptr, D3DLOCK_READONLY))) {
		return hr;
	}

	BITMAPINFOHEADER* bih = (BITMAPINFOHEADER*)lpDib;
	memset(bih, 0, sizeof(BITMAPINFOHEADER));
	bih->biSize           = sizeof(BITMAPINFOHEADER);
	bih->biWidth          = framesize.cx;
	bih->biHeight         = framesize.cy;
	bih->biBitCount       = 32;
	bih->biPlanes         = 1;
	bih->biSizeImage      = DIBSIZE(*bih);

	std::unique_ptr<uint32_t[]> tmp_frame;
	if (rotation) {
		tmp_frame.reset(new(std::nothrow) uint32_t[bih->biWidth * bih->biHeight]);
	}

	RetrieveBitmapData(framesize.cx, framesize.cy, 32, tmp_frame ? (BYTE*)tmp_frame.get() : (BYTE*)(bih + 1), (BYTE*)r.pBits, r.Pitch);

	pRGB32Surface->UnlockRect();

	if (tmp_frame) {
		int w = bih->biWidth;
		int h = bih->biHeight;
		uint32_t* src = tmp_frame.get();
		uint32_t* out = (uint32_t*)(bih + 1);

		switch (rotation) {
		case 90:
			for (int x = w-1; x >= 0; x--) {
				for (int y = 0; y < h; y++) {
					*out++ = src[x + w*y];
				}
			}
			std::swap(bih->biWidth, bih->biHeight);
			break;
		case 180:
			for (int i = w*h - 1; i >= 0; i--) {
				*out++ = src[i];
			}
			break;
		case 270:
			for (int x = 0; x < w; x++) {
				for (int y = h-1; y >= 0; y--) {
					*out++ = src[x + w*y];
				}
			}
			std::swap(bih->biWidth, bih->biHeight);
			break;
		}
	}

	return S_OK;
}

STDMETHODIMP CDX9AllocatorPresenter::GetDisplayedImage(LPVOID* dibImage)
{
	CheckPointer(m_pDevice9, E_ABORT);

	// use the back buffer, because the display profile is applied to the front buffer
	CComPtr<IDirect3DSurface9> pBackBuffer;
	HRESULT hr = m_pDevice9->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pBackBuffer);
	if (FAILED(hr)) {
		return hr;
	}

	const UINT width  = m_windowRect.Width();
	const UINT height = m_windowRect.Height();
	CComPtr<IDirect3DSurface9> pDestSurface;
	hr = m_pDevice9->CreateRenderTarget(width, height, D3DFMT_X8R8G8B8, D3DMULTISAMPLE_NONE, 0, TRUE, &pDestSurface, nullptr);
	if (FAILED(hr)) {
		return hr;
	}

	hr = m_pDevice9->StretchRect(pBackBuffer, m_windowRect, pDestSurface, nullptr, D3DTEXF_NONE);
	if (FAILED(hr)) {
		return hr;
	}

	const UINT len = width * height * 4 + sizeof(BITMAPINFOHEADER);
	BYTE* p = (BYTE*)LocalAlloc(LMEM_FIXED, len); // only this allocator can be used
	if (!p) {
		return E_OUTOFMEMORY;
	}

	BITMAPINFOHEADER* pBIH = (BITMAPINFOHEADER*)p;
	ZeroMemory(pBIH, sizeof(BITMAPINFOHEADER));
	pBIH->biSize      = sizeof(BITMAPINFOHEADER);
	pBIH->biWidth     = width;
	pBIH->biHeight    = height;
	pBIH->biBitCount  = 32;
	pBIH->biPlanes    = 1;
	pBIH->biSizeImage = DIBSIZE(*pBIH);

	D3DLOCKED_RECT r;
	hr = pDestSurface->LockRect(&r, nullptr, D3DLOCK_READONLY);
	if (S_OK == hr) {
		RetrieveBitmapData(width, height, 32, (BYTE*)(pBIH + 1), (BYTE*)r.pBits, r.Pitch);
		hr = pDestSurface->UnlockRect();
	}

	if (FAILED(hr)) {
		LocalFree(p);
		return hr;
	}

	*dibImage = p;

	return S_OK;
}

STDMETHODIMP CDX9AllocatorPresenter::ClearPixelShaders(int target)
{
	CAutoLock cRenderLock(&m_RenderLock);

	return ClearCustomPixelShaders(target);
}

STDMETHODIMP CDX9AllocatorPresenter::AddPixelShader(int target, LPCWSTR name, LPCSTR profile, LPCSTR sourceCode)
{
	CAutoLock cRenderLock(&m_RenderLock);

	return AddCustomPixelShader(target, sourceCode, profile);
}

void CDX9AllocatorPresenter::OnChangeInput(CComPtr<IPin> pPin)
{
	CMediaType input_mt;

	if (pPin->ConnectionMediaType(&input_mt) == S_OK) {
		// set framerate
		ExtractAvgTimePerFrame(&input_mt, m_rtTimePerFrame);
		if (m_rtTimePerFrame == 1) { // if framerate not set by Video Decoder - choose 23.976
			m_rtTimePerFrame = 417083;
		}

		// set mixer format string
		CString subtypestr = GetGUIDString(input_mt.subtype);
		if (StartsWith(subtypestr, L"MEDIASUBTYPE_")) {
			m_strInputFmt = subtypestr.Mid(13);
		} else {
			if (auto pBIH = GetBitmapInfoHeader(&input_mt)) {
				auto pbiComp = (char*)&pBIH->biCompression;
				m_strInputFmt.Format(L"%C%C%C%C",
					pbiComp[0],
					pbiComp[1],
					pbiComp[2],
					pbiComp[3]);
			}
		}

		if (input_mt.formattype == FORMAT_VideoInfo2) {
			VIDEOINFOHEADER2* vih2 = (VIDEOINFOHEADER2*)input_mt.pbFormat;
			if (vih2->dwControlFlags & (AMCONTROL_USED | AMCONTROL_COLORINFO_PRESENT)) {
				DXVA2_ExtendedFormat exfmt;
				exfmt.value = vih2->dwControlFlags;
				if (s_nominalrange[exfmt.NominalRange]) {
					m_strInputFmt.AppendFormat(L", %hs", s_nominalrange[exfmt.NominalRange]);
				}
				if (s_transfermatrix[exfmt.VideoTransferMatrix]) {
					m_strInputFmt.AppendFormat(L", %hs", s_transfermatrix[exfmt.VideoTransferMatrix]);
				}
				if (s_transferfunction[exfmt.VideoTransferFunction]) {
					m_strInputFmt.AppendFormat(L", %hs", s_transferfunction[exfmt.VideoTransferFunction]);
				}
			}
		}

		// set input DXVA2_ExtendedFormat and init shaders for image correction
		InitCorrectionPass(input_mt);
	}

	// set decoder string
	m_Decoder.Empty();
	CComPtr<IPin> pPinTo;
	if (pPin && SUCCEEDED(pPin->ConnectedTo(&pPinTo)) && pPinTo) {
		IBaseFilter* pBF = nullptr;

		do {
			pBF = GetFilterFromPin(pPinTo);
			CLSID clsid = GetCLSID(pBF);
			CComQIPtr<IDirectVobSub> pDVS = pBF;

			if (!pDVS // VSFilter, xy-VSFilter
				&& clsid != CLSID_ffdshowRawVideoFilter // ffdshow raw video filter
				&& clsid != GUIDFromCString(L"{FCC4769C-1E45-4E60-8CBF-B159B2584587}") // Bluesky Frame Rate Converter
				&& clsid != GUIDFromCString(L"{848E3162-C71A-4191-A0BE-0FFC449A7A35}")) { // DmitriRender
				// skip some filters (not decoders)
				break;
			}

			pPinTo = GetUpStreamPin(pBF, GetFirstPin(pBF));
		} while (pPinTo);

		if (pBF) {
			m_Decoder = GetFilterName(pBF);
		}
	}
}

// ID3DFullscreenControl
STDMETHODIMP CDX9AllocatorPresenter::SetD3DFullscreen(bool fEnabled)
{
	const bool bWasPlain = IsPlainD3D9Mode();
	m_bIsFullscreen = fEnabled;
	// NV3D mode: plain D3D9 in exclusive fullscreen, 9Ex in a window - the device must be re-created
	if (bWasPlain != IsPlainD3D9Mode() && m_pDevice9) {
		DLog(L"CDX9AllocatorPresenter::SetD3DFullscreen() : plain/9Ex device change - need re-create the device");
		m_bPendingResetDevice = true;
		SendResetRequest();
	}
	return S_OK;
}

STDMETHODIMP CDX9AllocatorPresenter::GetD3DFullscreen(bool* pfEnabled)
{
	CheckPointer(pfEnabled, E_POINTER);
	*pfEnabled = m_bIsFullscreen;
	return S_OK;
}

// IMPC3DOverlay

// Main thread. The data is copied; the texture is built lazily by DrawMenuOverlay on the render thread.
STDMETHODIMP CDX9AllocatorPresenter::SetOverlayARGB(const DWORD* pARGB, int width, int height)
{
	CAutoLock lock(&m_OverlayLock);
	if (!pARGB || width <= 0 || height <= 0) {
		m_OverlayData.clear();
		m_OverlaySize.SetSize(0, 0);
	} else {
		m_OverlayData.assign(pARGB, pARGB + (size_t)width * height);
		m_OverlaySize.SetSize(width, height);
	}
	m_bOverlayDirty = true;
	return S_OK;
}

// Draws the menu graphics over the video of one eye (called once per eye by Paint). The image covers the whole video frame.
void CDX9AllocatorPresenter::DrawMenuOverlay(const CRect& rDstVid)
{
	CAutoLock lock(&m_OverlayLock);
	if (m_OverlayData.empty()) {
		return;
	}

	if (m_bOverlayDirty || !m_pOverlayTexture) {
		if (m_pOverlayTexture) {
			D3DSURFACE_DESC desc = {};
			m_pOverlayTexture->GetLevelDesc(0, &desc);
			if ((int)desc.Width != m_OverlaySize.cx || (int)desc.Height != m_OverlaySize.cy) {
				m_pOverlayTexture.Release();
			}
		}
		if (!m_pOverlayTexture
				&& FAILED(m_pDevice9->CreateTexture(m_OverlaySize.cx, m_OverlaySize.cy, 1, D3DUSAGE_DYNAMIC, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_pOverlayTexture, nullptr))) {
			return;
		}
		D3DLOCKED_RECT lr;
		if (SUCCEEDED(m_pOverlayTexture->LockRect(0, &lr, nullptr, D3DLOCK_DISCARD))) {
			BYTE* dst = (BYTE*)lr.pBits;
			// AlphaBlt uses the subtitle convention: premultiplied colour, alpha inverted (0 = opaque, 255 = transparent).
			// The menu data has normal alpha, so flip it; otherwise every transparent pixel blacked out the video.
			for (int y = 0; y < m_OverlaySize.cy; y++, dst += lr.Pitch) {
				const DWORD* s = &m_OverlayData[(size_t)y * m_OverlaySize.cx];
				DWORD* d = (DWORD*)dst;
				for (int x = 0; x < m_OverlaySize.cx; x++) {
					d[x] = s[x] ^ 0xff000000;
				}
			}
			m_pOverlayTexture->UnlockRect(0);
			m_bOverlayDirty = false;
		}
	}

	CRect rSrc(0, 0, m_OverlaySize.cx, m_OverlaySize.cy);
	CRect rDst(rDstVid);
	AlphaBlt(rSrc, rDst, m_pOverlayTexture);
}
