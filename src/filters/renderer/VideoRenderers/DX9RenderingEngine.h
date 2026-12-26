/*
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

#pragma once

#define DXVA2VP 1
#define DXVAHDVP 1

#include "AllocatorCommon.h"
#include "PixelShaderCompiler.h"
#include <d3d9.h>
#include <dxva2api.h>
#if DXVAHDVP
#include <dxvahd.h>
#endif
#include "AllocatorPresenterImpl.h"

namespace DSObjects
{
	enum {
		shader_bspline_x,
		shader_bspline_y,
		shader_mitchell_x,
		shader_mitchell_y,
		shader_catmull_x,
		shader_catmull_y,
		shader_bicubic06_x,
		shader_bicubic06_y,
		shader_bicubic08_x,
		shader_bicubic08_y,
		shader_bicubic10_x,
		shader_bicubic10_y,
		shader_lanczos2_x,
		shader_lanczos2_y,
		shader_lanczos3_x,
		shader_lanczos3_y,
		shader_downscaler_simple_x,
		shader_downscaler_simple_y,
		shader_downscaler_box_x,
		shader_downscaler_box_y,
		shader_downscaler_bilinear_x,
		shader_downscaler_bilinear_y,
		shader_downscaler_hamming_x,
		shader_downscaler_hamming_y,
		shader_downscaler_bicubic_x,
		shader_downscaler_bicubic_y,
		shader_downscaler_lanczos_x,
		shader_downscaler_lanczos_y,
		shader_count
	};

	// NVIDIA 3D Vision stereo image signature (see STEREO3D_TopBottom_to_NV3D). It is written into the extra last row
	// of a (2 * eye width) x (eye height + 1) surface that is StretchRect'ed to the back buffer of a plain D3D9 device.
	constexpr DWORD NVSTEREO_IMAGE_SIGNATURE = 0x4433564e; // 'NV3D'
	struct NVSTEREOIMAGEHEADER {
		DWORD dwSignature;
		DWORD dwWidth;  // width of the whole side-by-side image (2 x eye width)
		DWORD dwHeight; // height of one eye
		DWORD dwBPP;
		DWORD dwFlags;
	};

	class CDX9RenderingEngine
		: public CAllocatorPresenterImpl
	{
	protected:
		static const int MAX_VIDEO_SURFACES = RS_EVRBUFFERS_MAX;

		// Variables initialized/managed by the allocator-presenter!
		// Base interfaces are used for all ordinary calls. The Ex interfaces are optional (can be null) and
		// are used only for Ex-only methods (ResetEx, PresentEx, CheckDeviceState, DXVA-HD ...).
		CComPtr<IDirect3D9>			m_pD3D9;
		CComPtr<IDirect3D9Ex>		m_pD3D9Ex;
		CComPtr<IDirect3DDevice9>	m_pDevice9;
		CComPtr<IDirect3DDevice9Ex>	m_pDevice9Ex;
		CComPtr<IDirect3DDevice9>	m_pDevice9Refresh; // used only for GetRasterStatus()

		ExtraRendererSettings m_ExtraSets;

		bool m_bDeviceResetRequested = false;
		bool m_bPendingResetDevice   = false;
		bool m_bNeedResetDevice      = false;

		D3DFORMAT					m_BackbufferFmt = D3DFMT_X8R8G8B8;
		D3DFORMAT					m_DisplayFmt    = D3DFMT_X8R8G8B8;
		CSize						m_ScreenSize;
		unsigned					m_nSurfaces    = 4; // Total number of DX Surfaces
		UINT32						m_iCurSurface  = 0; // Surface currently displayed
		DWORD						m_D3D9VendorId = 0;
		bool						m_bFP16Support = true; // don't disable hardware features before initializing a renderer

		// Variables initialized/managed by this class but can be accessed by the allocator-presenter
		D3DFORMAT					m_VideoBufferFmt = D3DFMT_X8R8G8B8;
		D3DFORMAT					m_SurfaceFmt     = D3DFMT_X8R8G8B8;

		CComPtr<IDirect3DTexture9>	m_pVideoTextures[MAX_VIDEO_SURFACES];
		CComPtr<IDirect3DSurface9>	m_pVideoSurfaces[MAX_VIDEO_SURFACES];

		bool						m_bColorManagement = false;
		bool						m_bDither          = false;
		DXVA2_ExtendedFormat		m_inputExtFormat = {};
		CString						m_strMixerOutputFmt;
		const wchar_t*				m_wsResizer    = nullptr;
		const wchar_t*				m_wsResizer2   = nullptr;
		const wchar_t*				m_wsCorrection = nullptr;
		CString						m_strFinalPass;

		HMODULE m_hDxva2Lib = nullptr;

		CDX9RenderingEngine(HWND hWnd, HRESULT& hr, CString *_pError);
		~CDX9RenderingEngine();

		void InitRenderingEngine();
		void CleanupRenderingEngine();

		HRESULT CreateVideoSurfaces();
		void FreeVideoSurfaces();
		void FreeScreenTextures();

		HRESULT RenderVideo(IDirect3DSurface9* pRenderTarget, const CRect& srcRect, const CRect& destRect);
		HRESULT Stereo3DTransform(IDirect3DSurface9* pRenderTarget, const CRect& destRect);

		// a stacked frame (W x 2H, e.g. MVC decoded to top-bottom) is taller than it is wide (about); a 2D frame is not.
		// Also the "full top-bottom" test: the eye is H/2 high, a half top-bottom frame keeps H.
		bool IsStackedFrame() const { return m_nativeVideoSize.cy * 10 >= m_nativeVideoSize.cx * 9; }
		// "full side by side" (e.g. 3840x1080): the eye is W/2 wide, a half side by side frame keeps W
		bool IsFullSBSFrame() const { return m_nativeVideoSize.cx * 10 >= m_nativeVideoSize.cy * 25; }
		bool IsNV3DMode() const { return m_Stereo3DSets.iTransform == STEREO3D_TopBottom_to_NV3D; }
		// STEREO3D_TopBottom_to_SBS_Full/Half: both eyes side by side
		bool IsSBSMode() const { return m_Stereo3DSets.iTransform == STEREO3D_TopBottom_to_SBS_Full || m_Stereo3DSets.iTransform == STEREO3D_TopBottom_to_SBS_Half; }
		// STEREO3D_TopBottom_to_FramePacked: HDMI frame packing layout, left eye on top, 45/1080 gap, right eye below.
		// The gap is always round(H * 45 / 1080).
		bool IsFramePackedCustom() const { return m_Stereo3DSets.iTransform == STEREO3D_TopBottom_to_FramePacked; }
		// STEREO3D_TopBottom_to_WinStereo: each eye is drawn at full window size into its own shared texture and the two are shown
		// through a DXGI stereo swap chain (see CWinStereoPresenter). One eye is reported as the picture size.
		bool IsWinStereo() const { return m_Stereo3DSets.iTransform == STEREO3D_TopBottom_to_WinStereo; }
		// the five MPC-3D output transforms: they draw one picture per eye from the source layout below
		bool IsMPC3DTransform() const { return IsNV3DMode() || IsSBSMode() || IsFramePackedCustom() || IsWinStereo(); }
		// the single place that decides the source layout of the four transforms: STEREO3D_SRC_2D / _SBS / _TB.
		// Auto: a stacked frame is top-bottom (left eye on top, the MVC decoder does the eye swap), otherwise 2D.
		int EffectiveSourceLayout() const;
		// the effective layout holds two eyes (not 2D) and one of the four transforms is active
		bool IsStereoSource() const { return IsMPC3DTransform() && EffectiveSourceLayout() != STEREO3D_SRC_2D; }
		// an explicit side by side / top-bottom file (picked or detected), not MVC / a stacked frame: its picture subtitles
		// are split per eye, drawn from one copy or whole; the subtitles of the others stay 2D with the offsets of the disc
		bool IsSBSTBSource() const { return IsStereoSource() && (m_Stereo3DSets.iSourceLayout == STEREO3D_SRC_SBS || m_Stereo3DSets.iSourceLayout == STEREO3D_SRC_TB); }
		// STEREO3D_SUBS_SPLIT / _LEFT / _WHOLE to draw the given picture subtitle with: the setting, and for Auto the verdict
		// from where the picture has ink (see SubPicStereoInk), found once per subtitle picture and kept until the next one
		int ResolveSubtitleMode(ISubPic* pSubPic);
		// which half of the source (0 = top / left, 1 = bottom / right) the eye shows: the same rule as GetEyeSrcRects
		int EyeSrcHalf(int eye) const { return (m_Stereo3DSets.bSourceSwap && m_Stereo3DSets.iSourceLayout != STEREO3D_SRC_AUTO) ? 1 - eye : eye; }
		// verdict of the last analysed subtitle picture and what it was found for (the picture, its times and area, the layout)
		int            m_nSubtitleVerdict = STEREO3D_SUBS_SPLIT; // until a picture says otherwise: the copies are made for the halves
		const ISubPic* m_pVerdictSubPic = nullptr;
		REFERENCE_TIME m_rtVerdictStart = -1;
		REFERENCE_TIME m_rtVerdictStop = -1;
		CRect          m_rcVerdictDirty;
		int            m_nVerdictLayout = 0;
		// source rects of the left (0) and right (1) eye in the native frame (2D: the whole frame for both)
		void GetEyeSrcRects(CRect r[2]) const;
		// copies the finished eye image (the whole pBackBuffer) into the left (eye 0) or right (eye 1) half of m_pNV3DSurface
		HRESULT NV3DCopyEye(IDirect3DSurface9* pBackBuffer, int eye);
		// writes the NV3D signature into the last row of m_pNV3DSurface and StretchRect's it to pBackBuffer
		HRESULT NV3DPresent(IDirect3DSurface9* pBackBuffer);

		HRESULT DrawRect(const D3DCOLOR _Color, const CRect &_Rect);
		HRESULT AlphaBlt(RECT* pSrc, RECT* pDst, IDirect3DTexture9* pTexture);

		HRESULT ClearCustomPixelShaders(int target);
		HRESULT AddCustomPixelShader(int target, LPCSTR sourceCode, LPCSTR profile);

		HRESULT InitCorrectionPass(const AM_MEDIA_TYPE& mt);

		D3DCAPS9					m_Caps = {};

#if DXVA2VP
		CComPtr<IDirectXVideoProcessorService> m_pDXVA2_VPService;
		CComPtr<IDirectXVideoProcessor> m_pDXVA2_VP;

		DXVA2_VideoDesc          m_VideoDesc = {};
		DXVA2_VideoProcessorCaps m_VPCaps    = {};

		DXVA2_Fixed32 m_ProcAmpValues[4] = {};
		DXVA2_Fixed32 m_NFilterValues[6] = {};
		DXVA2_Fixed32 m_DFilterValues[6] = {};
#endif
#if DXVAHDVP
		CComPtr<IDXVAHD_Device>         m_pDXVAHD_Device;
		CComPtr<IDXVAHD_VideoProcessor> m_pDXVAHD_VP;
#endif

		CComPtr<IDirect3DTexture9>	m_pFrameTextures[2];
		CComPtr<IDirect3DTexture9>	m_pRotateTexture;
		CComPtr<IDirect3DTexture9>	m_pResizeTexture;
		CComPtr<IDirect3DTexture9>	m_pScreenSpaceTextures[2];
		CComPtr<IDirect3DSurface9>	m_pNV3DSurface; // lockable render target (2 * BW) x (BH + 1), D3DPOOL_DEFAULT. Released in CleanupRenderingEngine().
		CComPtr<IDirect3DSurface9>	m_pNV3DEye; // borderless NVIDIA 3D: render target of the size of the back buffer, each eye is drawn into it. Released there too.
		unsigned					m_iScreenTex = 0;

		int							m_ScreenSpaceTexWidth  = 0;
		int							m_ScreenSpaceTexHeight = 0;

		int							m_iRotation = 0; // total rotation angle clockwise of frame (0, 90, 180 or 270 deg.)
		bool						m_bFlip = false; // horizontal flip. for vertical flip use together with a rotation of 180 deg.

		std::unique_ptr<CPixelShaderCompiler> m_pPSC;

		// Settings
		VideoSystem					m_InputVideoSystem = VIDEO_SYSTEM_UNKNOWN;
		AmbientLight				m_AmbientLight     = AMBIENT_LIGHT_BRIGHT;
		ColorRenderingIntent		m_RenderingIntent  = COLOR_RENDERING_INTENT_PERCEPTUAL;
		CStringW					m_ICMProfile;

		// Custom pixel shaders
		CComPtr<IDirect3DPixelShader9>	m_pPSCorrection;
		std::list<CExternalPixelShader>	m_pCustomPixelShaders;

		// Resizers
		CComPtr<IDirect3DPixelShader9>	m_pResizerPixelShaders[shader_count];

		// Final pass
		bool							m_bFinalPass = false;
		const unsigned					m_Lut3DSize = 64; // 64x64x64 LUT is enough for high-quality color management
		const unsigned					m_Lut3DEntryCount = 64 * 64 * 64;
		CComPtr<IDirect3DVolumeTexture9> m_pLut3DTexture;
		CComPtr<IDirect3DTexture9>		m_pDitherTexture;
		CComPtr<IDirect3DPixelShader9>	m_pFinalPixelShader;

		// Custom screen space pixel shaders
		std::list<CExternalPixelShader>	m_pCustomScreenSpacePixelShaders;
		CComPtr<IDirect3DPixelShader9>	m_pConvertToInterlacePixelShader;

#if DXVA2VP
		BOOL InitializeDXVA2VP(int width, int height);
		BOOL CreateDXVA2VPDevice(REFGUID guid);
		HRESULT TextureResizeDXVA2(IDirect3DTexture9* pTexture, const CRect& srcRect, const CRect& destRect);
#endif
#if DXVAHDVP
		BOOL InitializeDXVAHDVP(int width, int height);
		HRESULT TextureResizeDXVAHD(IDirect3DTexture9* pTexture, const CRect& srcRect, const CRect& destRect);
#endif

		// init processing textures
		HRESULT InitVideoTextures();
		HRESULT InitScreenSpaceTextures(unsigned count);

		// Resizers
		HRESULT InitShaderResizer(int resizer);
		HRESULT TextureResize(IDirect3DTexture9* pTexture, const CRect& srcRect, const CRect& destRect, D3DTEXTUREFILTERTYPE filter);
		HRESULT TextureResizeShader(IDirect3DTexture9* pTexture, const CRect& srcRect, const CRect& destRect, int iShader);
		HRESULT ApplyResize(IDirect3DTexture9* pTexture, const CRect& srcRect, const CRect& destRect, int resizer, int y);
	protected:
		HRESULT Resize(IDirect3DTexture9* pTexture, const CRect& srcRect, const CRect& destRect);

		// Final pass
		HRESULT InitFinalPass();
		void UpdateFinalPassStr();
		void CleanupFinalPass();
		HRESULT CreateIccProfileLut(wchar_t* profilePath, float* lut3D);
		HRESULT FinalPass(IDirect3DTexture9* pTexture);

		HRESULT TextureCopy(IDirect3DTexture9* pTexture);
		bool ClipToSurface(IDirect3DSurface9* pSurface, CRect& s, CRect& d);

	public:
		// IAllocatorPresenter
		STDMETHODIMP_(SIZE) GetVideoSize() override;
		STDMETHODIMP_(SIZE) GetVideoSizeAR() override;
		STDMETHODIMP SetRotation(int rotation) override;
		STDMETHODIMP_(int) GetRotation() override;
		STDMETHODIMP SetFlip(bool flip) override;
		STDMETHODIMP_(bool) GetFlip() override;

		// ISubRenderOptions
		STDMETHODIMP GetInt(LPCSTR field, int* value) override;
		STDMETHODIMP GetString(LPCSTR field, LPWSTR* value, int* chars) override;
	};

}
