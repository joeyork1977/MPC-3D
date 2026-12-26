/*
 * (C) 2003-2006 Gabest
 * (C) 2006-2023 see Authors.txt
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

#include "DX9RenderingEngine.h"
#include <dx/d3dx9.h>
#include <evr9.h>
#include "CPUUsage.h"
#include "GPUUsage.h"
#include "MemUsage.h"
#include <deque>
#include <mutex>
#include <ID3DFullscreenControl.h>
#include <IMPC3DOverlay.h>
#include <MediaOffset3D.h>
#include "D3DUtil/D3D9Font.h"
#include "StereoWinPresenter.h"

#define NB_JITTER        126

class CFocusThread;

namespace DSObjects
{

	class CDX9AllocatorPresenter
		: public CDX9RenderingEngine
		, public ID3DFullscreenControl
		, public IMPC3DOverlay
	{
	protected:
		UINT	m_CurrentAdapter = UINT_MAX;
		UINT	m_AdapterCount   = 0;

		BOOL	m_bCompositionEnabled;
		int		m_OrderedPaint = 0;
		int		m_VSyncMode    = 0;
		bool	m_bIsFullscreen;
		bool	m_bNeedCheckSample = true;
		DWORD	m_MainThreadId     = 0;
		bool	m_bResizingDevice  = false;

		HWND	m_hWndVR = nullptr;
		bool	m_bNeedCreateWindow = true;

		bool	m_bEnableSubPic = true;
		bool	m_bPreviewMode = false;

		HMODULE m_hD3D9;
		HRESULT (__stdcall * m_pfDirect3DCreate9Ex)(UINT SDKVersion, IDirect3D9Ex**) = nullptr;
		IDirect3D9* (__stdcall * m_pfDirect3DCreate9)(UINT SDKVersion) = nullptr; // plain D3D9, used for STEREO3D_TopBottom_to_NV3D

		CCritSec m_RenderLock;

		CComPtr<ID3DXLine> m_pLine;
		CD3D9Font m_Font3D;
		bool m_bFont3DUpdate = true;

		bool                       m_bAlphaBitmapEnable = false;
		CComPtr<IDirect3DTexture9> m_pAlphaBitmapTexture;

		// MPC-3D: the mouse pointer drawn into each eye (Stereo3DSettings::bPointer). D3DPOOL_DEFAULT: made again after a reset.
		CComPtr<IDirect3DTexture9> m_pPointerTexture;
		CSize                      m_szPointer;
		CPoint                     m_ptPointerHot;
		HRESULT CreatePointerTexture();
		void DrawPointer(const CRect& rcWnd);

		// IMPC3DOverlay: Blu-ray menu graphics (premultiplied ARGB, one video frame)
		CCritSec                   m_OverlayLock;
		std::vector<DWORD>         m_OverlayData;
		CSize                      m_OverlaySize;
		bool                       m_bOverlayDirty = false;
		CComPtr<IDirect3DTexture9> m_pOverlayTexture;
		void DrawMenuOverlay(const CRect& rDstVid);
		MFVideoAlphaBitmapParams   m_AlphaBitmapParams = {};

		HANDLE LockD3DDevice();
		void UnlockD3DDevice(HANDLE& lockOwner);

		// Fullscreen NVIDIA stereo has a device of its own: a plain one in exclusive fullscreen, a 9Ex one with the flip model in a
		// borderless window (with the plain device both eyes got the right picture there). In the player's window the
		// NV3D mode shows the left eye in 2D on the normal 9Ex device (plain windowed devices deadlocked on re-creation).
		bool IsPlainD3D9Mode() const { return m_Stereo3DSets.iTransform == STEREO3D_TopBottom_to_NV3D && m_bIsFullscreen; }
		// a new NVIDIA mode device shows the two eyes side by side until the driver has seen enough frames
		std::atomic<LONGLONG> m_llNV3DWaitStart = 0; // since when; 0: not waiting any more
		unsigned m_nNV3DWaitFrames = 0;
		bool m_bNV3DDevice = false; // m_pDevice9 was made for fullscreen NVIDIA stereo
		bool m_bNV3DOccluded = false; // borderless: the last picture was not shown (lock screen, mode change)
		bool m_bNV3DWaitOn = false; // NVAPI says that 3D is on
		bool m_bNV3DModeLost = false; // borderless: the display left the 3D mode by itself (AV receiver off), black until the player reacts
		CSize m_szNV3DMode; // borderless: the display mode in which 3D was started
		UINT m_uNV3DModeHz = 0;
		HRESULT CreateD3D9Interfaces(bool bPlain, CComPtr<IDirect3D9>& pD3D, CComPtr<IDirect3D9Ex>& pD3DEx);

		// STEREO3D_TopBottom_to_WinStereo: the D3D11 / DXGI stereo presenter and the two shared eye textures (D3DFMT_A8R8G8B8, same
		// adapter) it reads. The windows and the swap chain live on the UI thread, see StereoWinPresenter.h.
		CWinStereoPresenter        m_WinStereo;
		CComPtr<IDirect3DTexture9> m_pWSTex[2];
		CComPtr<IDirect3DSurface9> m_pWSSurf[2];
		HANDLE                     m_hWSShared[2] = {};
		CSize                      m_WSSize;
		CRect                      m_rcWSFullscreenRoot; // the player's window rect when it went fullscreen (the display mode change moves the monitor rect)
		HRESULT WinStereoEnsureSurfaces(const CSize& size);
		void WinStereoReleaseSurfaces();
		// the player's frame window covers the monitor without a caption: its fullscreen (not D3D exclusive)
		bool WinStereoWantsFullscreen();
		HRESULT WinStereoPresent(bool bVSync);

		HRESULT CreateDevice(CString &_Error);
		HRESULT AllocSurfaces();
		void DeleteSurfaces();

		HRESULT ResetD3D9Device();
		HRESULT InitializeISR(CString& _Error, const CSize& desktopSize);

		LONGLONG m_LastAdapterCheck;
		UINT GetAdapter(IDirect3D9 *pD3D);
		DWORD GetVertexProcessing();

		bool GetVBlank(int &_ScanLine, int &_bInVBlank, bool _bMeasureTime);
		bool WaitForVBlankRange(int &_RasterStart, int _RasterEnd, bool _bWaitIfInside, bool _bNeedAccurate, bool _bMeasure, HANDLE& lockOwner);
		bool WaitForVBlank(bool &_Waited, HANDLE& lockOwner);
		int GetVBlackPos();
		void CalculateJitter(LONGLONG PerformanceCounter);
		virtual void OnVBlankFinished(bool fAll, LONGLONG PerformanceCounter) {}

		// Casimir666
		void				DrawStats();
		virtual void		OnResetDevice() {};
		void				SendResetRequest();

		double GetFrameTime();
		double GetFrameRate();

		long					m_nTearingPos = 0;

		HRESULT (__stdcall *m_pfD3DXCreateLine)(
			_In_  LPDIRECT3DDEVICE9 pDevice,
			_Out_ LPD3DXLINE        *ppLine
		) = nullptr;

		long					m_nUsedBuffer = 0;

		double					m_fAvrFps;						// Estimate the real FPS
		double					m_fJitterStdDev;				// Estimate the Jitter std dev
		int						m_iJitterMean;
		double					m_fSyncOffsetStdDev;
		double					m_fSyncOffsetAvr;
		double					m_DetectedRefreshRate = 0.0;

		CCritSec				m_RefreshRateLock;
		double					m_DetectedRefreshTime;
		double					m_DetectedRefreshTimePrim;
		double					m_DetectedScanlineTime;
		double					m_DetectedScanlineTimePrim;
		double					m_DetectedScanlinesPerFrame = 0.0;

		double GetRefreshRate() const { return m_DetectedRefreshRate ? m_DetectedRefreshRate : m_dRefreshRate; }
		LONG GetScanLines() const { return m_DetectedRefreshRate ? m_DetectedScanlinesPerFrame : m_ScreenSize.cy; }

		double					m_ldDetectedRefreshRateList[100];
		double					m_ldDetectedScanlineRateList[100];
		unsigned				m_DetectedRefreshRatePos;
		bool					m_bSyncStatsAvailable;
		int						m_Jitters[NB_JITTER];       // Jitter buffer for stats
		LONGLONG				m_llSyncOffsets[NB_JITTER]; // Sync offset time stats
		LONGLONG				m_llLastPerf;
		LONGLONG				m_JitterStdDev;
		LONGLONG				m_MaxJitter;
		LONGLONG				m_MinJitter;
		LONGLONG				m_MaxSyncOffset;
		LONGLONG				m_MinSyncOffset;
		unsigned				m_nNextJitter;
		unsigned				m_nNextSyncOffset;
		REFERENCE_TIME			m_rtTimePerFrame = 0;
		double					m_DetectedFrameRate;
		double					m_DetectedFrameTime;
		double					m_DetectedFrameTimeStdDev;
		bool					m_DetectedLock;
		LONGLONG				m_DetectedFrameTimeHistory[60];
		double					m_DetectedFrameTimeHistoryHistory[500];
		unsigned				m_DetectedFrameTimePos;

		double					m_TextScale = 1.0;

		int						m_VBlankEndWait;
		int						m_VBlankStartWait;
		LONGLONG				m_VBlankWaitTime;
		LONGLONG				m_VBlankLockTime;
		int						m_VBlankMin;
		int						m_VBlankMinCalc;
		int						m_VBlankMax;
		int						m_VBlankEndPresent;
		LONGLONG				m_VBlankStartMeasureTime;
		int						m_VBlankStartMeasure;

		LONGLONG				m_PresentWaitTime;
		LONGLONG				m_PresentWaitTimeMin;
		LONGLONG				m_PresentWaitTimeMax;

		LONGLONG				m_PaintTime;
		LONGLONG				m_PaintTimeMin;
		LONGLONG				m_PaintTimeMax;

		LONGLONG				m_WaitForGPUTime;

		LONGLONG				m_RasterStatusWaitTime;
		LONGLONG				m_RasterStatusWaitTimeMin;
		LONGLONG				m_RasterStatusWaitTimeMax;
		LONGLONG				m_RasterStatusWaitTimeMaxCalc;

		double					m_ClockDiffCalc;
		double					m_ClockDiffPrim;
		double					m_ClockDiff;

		double					m_TimeChangeHistory[100];
		double					m_ClockChangeHistory[100];
		unsigned				m_ClockTimeChangeHistoryPos;
		double					m_ModeratedTimeSpeed;
		double					m_ModeratedTimeSpeedPrim;
		double					m_ModeratedTimeSpeedDiff;

		bool					m_bCorrectedFrameTime = false;
		int						m_FrameTimeCorrection = 0;
		LONGLONG				m_LastFrameDuration   = 0;
		LONGLONG				m_LastSampleTime      = 0;

		CString					m_strInputFmt;
		CString					m_strProcessingFmt;
		CString					m_strBackbufferFmt;

		CString					m_D3D9Device;
		CString					m_D3D9DeviceName;

		CString					m_Decoder;

		void					OnChangeInput(CComPtr<IPin> pPin);

		CString					m_MonitorName;
		UINT16					m_nMonitorHorRes = 0;
		UINT16					m_nMonitorVerRes = 0;

		CRect					m_rcMonitor;

		D3DPRESENT_PARAMETERS	m_d3dpp;

		CCPUUsage				m_CPUUsage;
		CGPUUsage				m_GPUUsage;
		CMemUsage				m_MemUsage;

		CFocusThread*			m_FocusThread = nullptr;

		bool                       m_bDisplayChanged = false;

		CDX9AllocatorPresenter(HWND hWnd, bool bFullscreen, HRESULT& hr, CString &_Error);
		~CDX9AllocatorPresenter();

		HRESULT RegisterWindowClass();

	public:
		// IAllocatorPresenter
		STDMETHODIMP DisableSubPicInitialization() override;
		STDMETHODIMP EnablePreviewModeInitialization() override;
		STDMETHODIMP_(bool) Paint(bool fAll) override;
		STDMETHODIMP GetDIB(BYTE* lpDib, DWORD* size) override;
		STDMETHODIMP GetDisplayedImage(LPVOID* dibImage) override;
		STDMETHODIMP_(int) GetPixelShaderMode() override { return 9; }
		STDMETHODIMP ClearPixelShaders(int target) override;
		STDMETHODIMP AddPixelShader(int target, LPCWSTR name, LPCSTR profile, LPCSTR sourceCode) override;
		STDMETHODIMP_(bool) ResizeDevice() override;
		STDMETHODIMP_(bool) ResetDevice() override;
		STDMETHODIMP_(bool) DisplayChange() override;
		STDMETHODIMP_(void) ResetStats() override;
		STDMETHODIMP_(void) SetPosition(RECT w, RECT v) override;
		STDMETHODIMP_(void) SetExtraSettings(ExtraRendererSettings* pExtraSets) override;
		STDMETHODIMP_(void) SetStereo3DSettings(Stereo3DSettings* pStereo3DSets) override;

		// ID3DFullscreenControl
		STDMETHODIMP SetD3DFullscreen(bool fEnabled);
		STDMETHODIMP GetD3DFullscreen(bool* pfEnabled);

		// IMPC3DOverlay
		STDMETHODIMP SetOverlayARGB(const DWORD* pARGB, int width, int height);
	};
}
