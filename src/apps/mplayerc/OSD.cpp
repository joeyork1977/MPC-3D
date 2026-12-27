/*
 * (C) 2006-2025 see Authors.txt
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
#include "MainFrm.h"
#include "FullscreenWnd.h"
#include "DSUtil/SysVersion.h"
#include "DSUtil/FileHandle.h"
#include "WicUtils.h"
#include "OSD.h"
#include "controls/MenuEx.h"

#include <numeric>

#define SEEKBAR_HEIGHT       60
#define SLIDER_BAR_HEIGHT    10
#define SLIDER_CURSOR_HEIGHT 20
#define SLIDER_CURSOR_WIDTH  8
#define SLIDER_CHAP_HEIGHT   10
#define SLIDER_CHAP_WIDTH    4

#define OSD_COLOR_TRANSPARENT RGB(  0,   0,   0)
#define OSD_COLOR_BACKGROUND  RGB( 32,  40,  48)
#define OSD_COLOR_BORDER      RGB( 48,  56,  62)
#define OSD_COLOR_TEXT        RGB(224, 224, 224)
#define OSD_COLOR_BAR         RGB( 64,  72,  80)
#define OSD_COLOR_BAR2        RGB(  0, 123, 167)
#define OSD_COLOR_CURSOR      RGB(192, 200, 208)
#define OSD_COLOR_DEBUGCLR    RGB(128, 136, 144)

COSD::COSD(CMainFrame* pMainFrame)
	: m_pMainFrame(pMainFrame)
	, m_pWndInsertAfter(&wndNoTopMost)
	, m_nDEFFLAGS(SWP_NOACTIVATE | SWP_NOREDRAW | SWP_ASYNCWINDOWPOS | SWP_NOZORDER)
{
	if (SysVersion::IsWin8orLater()) {
		// remove SWP_NOZORDER for Win 8 and later - it's use WS_CHILD style
		m_nDEFFLAGS &= ~SWP_NOZORDER;
		m_pWndInsertAfter = &wndTop;
	}

	m_penBorder.CreatePen(PS_SOLID, 1, OSD_COLOR_BORDER);
	m_brushCursor.CreateSolidBrush(OSD_COLOR_CURSOR);
	m_brushBack.CreateSolidBrush(OSD_COLOR_BACKGROUND);
	m_brushBar.CreateSolidBrush (OSD_COLOR_BAR);
	m_brushBar2.CreateSolidBrush (OSD_COLOR_BAR2);
	m_brushChapter.CreateSolidBrush(OSD_COLOR_CURSOR);
	m_debugBrushBack.CreateSolidBrush(OSD_COLOR_DEBUGCLR);
	m_debugPenBorder.CreatePen(PS_SOLID, 1, OSD_COLOR_BORDER);

	ZeroMemory(&m_BitmapInfo, sizeof(m_BitmapInfo));
}

COSD::~COSD()
{
	EndTimer();

	if (m_MemDC) {
		m_MemDC.DeleteDC();
	}

	if (m_pButtonImages) {
		delete m_pButtonImages;
	}
}

HRESULT COSD::Create(CWnd* pWnd)
{
	DWORD dwStyle	= WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
	DWORD dwStyleEx	= WS_EX_TRANSPARENT | WS_EX_LAYERED;

	if (SysVersion::IsWin8orLater()) {
		dwStyle		|= WS_CHILD;
	} else {
		dwStyle		|= WS_POPUP;
		dwStyleEx	|= WS_EX_TOPMOST;
	}

	if (!CreateEx(dwStyleEx, AfxRegisterWndClass(0), nullptr, dwStyle, RECT{0,0,0,0}, pWnd, 0, nullptr)) {
		DLog(L"Failed to create OSD Window");
		return E_FAIL;
	}

	const CAppSettings& s = AfxGetAppSettings();
	SetLayeredWindowAttributes(RGB(255, 0, 255), 255 - s.nOSDTransparent, LWA_ALPHA | LWA_COLORKEY);
	if (s.ShowOSD.Enable) {
		Start(pWnd);
	}

	return S_OK;
}

IMPLEMENT_DYNAMIC(COSD, CWnd)

BEGIN_MESSAGE_MAP(COSD, CWnd)
	ON_MESSAGE_VOID(WM_OSD_HIDE, OnHide)
	ON_MESSAGE_VOID(WM_OSD_DRAW, OnDrawWnd)
	ON_WM_CREATE()
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
END_MESSAGE_MAP()

void COSD::OnHide()
{
	ShowWindow(SW_HIDE);
}

void COSD::OnDrawWnd()
{
	DrawWnd();
}

void COSD::OnSize(UINT nType, int cx, int cy)
{
	if (m_pWnd && m_pMFVMB) {
		if (m_bSeekBarVisible || m_bFlyBarVisible) {
			m_bCursorMoving		= false;
			m_bSeekBarVisible	= false;
			m_bFlyBarVisible	= false;
		}

		CalcSeekbar();
		CalcFlybar();

		InvalidateBitmapOSD();
		UpdateBitmap();
	}
	else if (m_pWnd) {
		//PostMessageW(WM_OSD_DRAW);
		DrawWnd();
	}
}

void COSD::UpdateBitmap()
{
	CAutoLock Lock(&m_Lock);

	CWindowDC dc(m_pWnd);

	if (m_MemDC) {
		m_MemDC.DeleteDC();
	}

	ZeroMemory(&m_BitmapInfo, sizeof(m_BitmapInfo));

	if (m_MemDC.CreateCompatibleDC(&dc)) {
		BITMAPINFO	bmi = {0};
		HBITMAP		hbmpRender;

		ZeroMemory(&bmi.bmiHeader, sizeof(BITMAPINFOHEADER));
		bmi.bmiHeader.biSize		= sizeof(BITMAPINFOHEADER);
		bmi.bmiHeader.biWidth		= m_rectWnd.Width();
		bmi.bmiHeader.biHeight		= -m_rectWnd.Height(); // top-down
		bmi.bmiHeader.biPlanes		= 1;
		bmi.bmiHeader.biBitCount	= 32;
		bmi.bmiHeader.biCompression	= BI_RGB;

		hbmpRender = CreateDIBSection(m_MemDC, &bmi, DIB_RGB_COLORS, nullptr, nullptr, 0);
		m_MemDC.SelectObject(hbmpRender);

		if (::GetObjectW(hbmpRender, sizeof(BITMAP), &m_BitmapInfo) != 0) {
			if (m_pMFVMB) {
				ZeroMemory(&m_MFVAlphaBitmap, sizeof(m_MFVAlphaBitmap));
				m_MFVAlphaBitmap.GetBitmapFromDC  = TRUE;
				m_MFVAlphaBitmap.bitmap.hdc       = m_MemDC;
				m_MFVAlphaBitmap.params.dwFlags   = MFVideoAlphaBitmap_SrcColorKey;
				m_MFVAlphaBitmap.params.clrSrcKey = OSD_COLOR_TRANSPARENT;
				m_MFVAlphaBitmap.params.rcSrc     = m_rectWnd;
				m_MFVAlphaBitmap.params.nrcDest   = { 0, 0, 1, 1 };
				m_MFVAlphaBitmap.params.fAlpha    = 1.0;
			}

			m_MemDC.SetTextColor(OSD_COLOR_TEXT);
			m_MemDC.SetBkMode(TRANSPARENT);
		}

		DeleteObject(hbmpRender);
	}
}

void COSD::Reset()
{
	m_bShowMessage = true;
	m_bPeriodicallyDisplayed = false;

	m_MainWndRect.SetRectEmpty();
	m_strMessage.Empty();

	m_SeekbarFont.DeleteObject();

	CalcSeekbar();
	CalcFlybar();
}

void COSD::Start(CWnd* pWnd, IMFVideoMixerBitmap* pMFVMB)
{
	m_pMFVMB	= pMFVMB;
	m_pMVTO		= nullptr;
	m_pWnd		= pWnd;
	m_OSDType	= OSD_TYPE_BITMAP;

	UseCurentMonitorDPI(pWnd->GetSafeHwnd());
	UpdateButtonImages();
	CreateFontInternal();

	Reset();

	UpdateBitmap();
}

void COSD::Start(CWnd* pWnd, IMadVRTextOsd* pMVTO)
{
	m_pMFVMB	= nullptr;
	m_pMVTO		= pMVTO;
	m_pWnd		= pWnd;
	m_OSDType	= OSD_TYPE_MADVR;

	Reset();
}

void COSD::Start(CWnd* pWnd)
{
	m_pMFVMB	= nullptr;
	m_pMVTO		= nullptr;
	m_pWnd		= pWnd;
	m_OSDType	= OSD_TYPE_GDI;

	UseCurentMonitorDPI(pWnd->GetSafeHwnd());
	UpdateButtonImages();
	CreateFontInternal();

	Reset();
}

void COSD::Stop()
{
	EndTimer();

	m_bCursorMoving			= false;
	m_bSeekBarVisible		= false;
	m_bFlyBarVisible		= false;
	m_bMouseOverExitButton	= false;
	m_bMouseOverCloseButton	= false;

	ClearMessage();

	m_pMFVMB.Release();
	m_pMVTO.Release();
	m_pWnd = nullptr;

	Reset();
}

void COSD::CalcSeekbar()
{
	if (m_pWnd && m_pMFVMB) {
		SliderCursorHeight = ScaleY(SLIDER_CURSOR_HEIGHT);
		SliderCursorWidth  = ScaleX(SLIDER_CURSOR_WIDTH);
		SliderChapHeight   = ScaleY(SLIDER_CHAP_HEIGHT);
		SliderChapWidth    = ScaleY(SLIDER_CHAP_WIDTH);

		int SeekBarHeight   = ScaleY(SEEKBAR_HEIGHT);
		int SliderBarHeight = ScaleY(SLIDER_BAR_HEIGHT);
		int hor8 = ScaleX(8);

		m_pWnd->GetClientRect(&m_rectWnd);

		m_rectSeekBar.left   = m_rectWnd.left    + hor8;
		m_rectSeekBar.right  = m_rectWnd.right   - hor8;
		m_rectSeekBar.top    = m_rectWnd.bottom  - SeekBarHeight;
		m_rectSeekBar.bottom = m_rectSeekBar.top + SeekBarHeight;

		m_rectSlider.left   = m_rectSeekBar.left  + hor8;
		m_rectSlider.right  = m_rectSeekBar.right - hor8;
		m_rectSlider.top    = m_rectSeekBar.top   + (m_rectSeekBar.Height() - SliderBarHeight) / 2;
		m_rectSlider.bottom = m_rectSlider.top + SliderBarHeight;

		m_rectPosText.SetRect(m_rectSlider.left + m_rectSlider.Width() / 2, m_rectSeekBar.top, m_rectSlider.right, m_rectSlider.top);


		if (m_SeekbarTextHeight != m_rectPosText.Height() || !m_SeekbarFont.GetSafeHandle()) {
			m_SeekbarFont.DeleteObject();

			m_SeekbarTextHeight = m_rectPosText.Height();

			LOGFONTW lf = {};
			lf.lfPitchAndFamily = DEFAULT_PITCH | FF_MODERN;
			lf.lfHeight = -(m_SeekbarTextHeight * 72 / 96);
			wcscpy_s(lf.lfFaceName, LF_FACESIZE, AfxGetAppSettings().strOSDFont);

			m_SeekbarFont.CreateFontIndirectW(&lf);
		}
	}
}

void COSD::CalcFlybar()
{
	if (m_pWnd) {
		m_pWnd->GetClientRect(&m_rectWnd);

		m_rectFlyBar.left        = m_rectWnd.left;
		m_rectFlyBar.right       = m_rectWnd.right;
		m_rectFlyBar.top         = m_rectWnd.top;
		m_rectFlyBar.bottom      = m_rectWnd.top           + ScaleY(100);

		m_rectExitButton.right   = m_rectWnd.right         - ScaleX(10);
		m_rectExitButton.top     = m_rectWnd.top           + ScaleY(10);
		m_rectExitButton.left    = m_rectExitButton.right  - m_nButtonHeight;
		m_rectExitButton.bottom  = m_rectExitButton.top    + m_nButtonHeight;

		m_rectCloseButton.right  = m_rectExitButton.left   - ScaleX(4);
		m_rectCloseButton.top    = m_rectExitButton.top;
		m_rectCloseButton.left   = m_rectCloseButton.right - m_nButtonHeight;
		m_rectCloseButton.bottom = m_rectCloseButton.top   + m_nButtonHeight;
	}
}

void COSD::DrawRect(CRect& rect, CBrush* pBrush, CPen* pPen)
{
	if (pPen) {
		m_MemDC.SelectObject(pPen);
	} else {
		m_MemDC.SelectStockObject(NULL_PEN);
	}

	if (pBrush) {
		m_MemDC.SelectObject(pBrush);
	} else {
		m_MemDC.SelectStockObject(HOLLOW_BRUSH);
	}

	m_MemDC.Rectangle(rect);
}

void COSD::DrawSeekbar()
{
	m_rectCursor.left = m_rectSlider.left;
	if (m_llSeekStop > 0) {
		m_rectCursor.left += (long)((m_rectSlider.Width() - SliderCursorWidth) * m_llSeekPos / m_llSeekStop);
	}
	m_rectCursor.right  = m_rectCursor.left + SliderCursorWidth;
	m_rectCursor.top    = m_rectSeekBar.top + (m_rectSeekBar.Height() - SliderCursorHeight) / 2;
	m_rectCursor.bottom = m_rectCursor.top + SliderCursorHeight;

	DrawRect(m_rectSeekBar, &m_brushBack, &m_penBorder);
	CRect rect(m_rectSlider);
	rect.right = m_rectCursor.left+1;
	DrawRect(rect, &m_brushBar2);
	rect.left = m_rectCursor.right-1;
	rect.right = m_rectSlider.right;
	DrawRect(rect, &m_brushBar);

	if (m_SeekbarFont.GetSafeHandle()) {
		CStringW text = ReftimeToString2(m_llSeekPos, false);
		if (m_llSeekStop > 0) {
			text.Append(L" / ");
			text.Append(ReftimeToString2(m_llSeekStop, false));
		}

		m_MemDC.SelectObject(m_SeekbarFont);
		m_MemDC.SetTextColor(OSD_COLOR_CURSOR);
		m_MemDC.DrawText(text, &m_rectPosText, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	}

	if (AfxGetAppSettings().fChapterMarker) {
		CAutoLock lock(&m_CBLock);

		if (m_pChapterBag && m_pChapterBag->ChapGetCount() > 1 && m_llSeekStop != 0) {
			REFERENCE_TIME rt;
			for (DWORD i = 0; i < m_pChapterBag->ChapGetCount(); ++i) {
				if (SUCCEEDED(m_pChapterBag->ChapGet(i, &rt, nullptr))) {
					__int64 pos = m_rectSlider.Width() * rt / m_llSeekStop;
					if (pos < 0) {
						continue;
					}

					CRect r;
					r.left   = m_rectSlider.left + (LONG)pos - SliderChapWidth / 2;
					r.top    = m_rectSeekBar.top + (m_rectSeekBar.Height() - SliderChapHeight) / 2;
					r.right  = r.left + SliderChapWidth;
					r.bottom = r.top + SliderChapHeight;

					DrawRect(r, &m_brushChapter);
				}
			}
		}
	}

	DrawRect(m_rectCursor, &m_brushCursor);
}

void COSD::DrawFlybar()
{
	const int nImageExit = m_bMouseOverExitButton ? IMG_EXIT_A : IMG_EXIT;
	const int nImageClose = m_bMouseOverCloseButton ? IMG_CLOSE_A : IMG_CLOSE;

	m_pButtonImages->Draw(&m_MemDC, nImageExit, m_rectExitButton.TopLeft(), ILD_NORMAL);
	m_pButtonImages->Draw(&m_MemDC, nImageClose, m_rectCloseButton.TopLeft(), ILD_NORMAL);
}

void COSD::DrawMessage()
{
	if (m_BitmapInfo.bmWidth * m_BitmapInfo.bmHeight * (m_BitmapInfo.bmBitsPixel >> 3) == 0) {
		return;
	}

	if (m_nMessagePos != OSD_NOMESSAGE) {
		CRect rectText;
		CRect rectMessages;

		m_MemDC.SelectObject(m_MainFont);

		m_MemDC.DrawText(m_strMessage, &rectText, DT_CALCRECT | DT_NOPREFIX);
		rectText.InflateRect(20, 10);
		switch (m_nMessagePos) {
			case OSD_TOPLEFT :
				rectMessages = CRect(10, 10, std::min((rectText.right + 10), (m_rectWnd.right - 10)), (rectText.bottom + 12));
				break;
			case OSD_TOPRIGHT :
			default :
				rectMessages = CRect(std::max(10L, m_rectWnd.right - 10 - rectText.Width()), 10, m_rectWnd.right-10, rectText.bottom + 10);
				break;
		}

		//m_MemDC.BeginPath();
		//m_MemDC.RoundRect(rectMessages.left, rectMessages.top, rectMessages.right, rectMessages.bottom, 10, 10);
		//m_MemDC.EndPath();
		//m_MemDC.SelectClipPath(RGN_COPY);

		GradientFill(&m_MemDC, &rectMessages);

		UINT uFormat = DT_LEFT|DT_VCENTER|DT_NOPREFIX;

		if (rectText.right + 10 >= (rectMessages.right)) {
			uFormat |= DT_END_ELLIPSIS;
		}

		const CAppSettings& s = AfxGetAppSettings();

		CRect r;
		if (s.bOSDFontShadow) {
			r		= rectMessages;
			r.left	+= 12;
			r.top	+= 7;
			m_MemDC.SetTextColor(RGB(16, 24, 32));
			m_MemDC.DrawText(m_strMessage, &r, uFormat);
		}

		r		= rectMessages;
		r.left	+= 10;
		r.top	+= 5;
		m_MemDC.SetTextColor(s.clrFontABGR);
		m_MemDC.DrawText(m_strMessage, &r, uFormat);
	}
}

void COSD::DrawDebug()
{
	if (!m_debugMessages.empty()) {
		CString msg;
		auto it = m_debugMessages.cbegin();
		msg.Format(L"%s", *it++);

		while (it != m_debugMessages.cend()) {
			const CString& tmp = *it++;
			if (!tmp.IsEmpty()) {
				msg.AppendFormat(L"\r\n%s", tmp);
			}
		}

		m_MemDC.SelectObject(m_MainFont);

		CRect rectText;
		CRect rectMessages;
		m_MemDC.DrawText(msg, &rectText, DT_CALCRECT | DT_NOPREFIX);
		rectText.InflateRect(20, 10);

		int l, r, t, b;
		l = (m_rectWnd.Width() >> 1) - (rectText.Width() >> 1) - 10;
		r = (m_rectWnd.Width() >> 1) + (rectText.Width() >> 1) + 10;
		t = (m_rectWnd.Height() >> 1) - (rectText.Height() >> 1) - 10;
		b = (m_rectWnd.Height() >> 1) + (rectText.Height() >> 1) + 10;
		rectMessages = CRect(l, t, r, b);
		DrawRect(rectMessages, &m_debugBrushBack, &m_debugPenBorder);
		m_MemDC.DrawText(msg, &rectMessages, DT_CENTER | DT_VCENTER | DT_NOPREFIX);
	}
}

// MPC-3D: fullscreen picture split by the TV. The control bars and the fly bar are invisible (see CMainFrame::UpdateFullscreenSplit);
// a picture of them is drawn into the OSD bitmap at the same place, and the renderer draws the bitmap once per eye.
void COSD::DrawMirrorWindows()
{
	std::vector<HWND> wnds;
	m_pMainFrame->GetFSSplitMirrorWindows(wnds);
	if (wnds.empty() || !m_pWnd || !m_BitmapInfo.bmBits) {
		return;
	}

	CRect rcView;
	m_pWnd->GetWindowRect(&rcView);
	const HWND hFly = m_pMainFrame->GetFlyBarHwnd();
	const int bw = m_BitmapInfo.bmWidth;
	const int bh = m_BitmapInfo.bmHeight;
	DWORD* const pDstBits = (DWORD*)m_BitmapInfo.bmBits;

	for (const HWND hWnd : wnds) {
		CRect rc;
		::GetWindowRect(hWnd, &rc);
		const int w = rc.Width();
		const int h = rc.Height();
		if (w <= 0 || h <= 0) {
			continue;
		}
		rc.OffsetRect(-rcView.left, -rcView.top);

		BITMAPINFO bmi = {};
		bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bmi.bmiHeader.biWidth = w;
		bmi.bmiHeader.biHeight = -h; // top-down
		bmi.bmiHeader.biPlanes = 1;
		bmi.bmiHeader.biBitCount = 32;
		bmi.bmiHeader.biCompression = BI_RGB;
		DWORD* pSrc = nullptr;
		HDC hdc = ::CreateCompatibleDC(nullptr);
		HBITMAP hbm = ::CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void**)&pSrc, nullptr, 0);
		if (hbm && pSrc) {
			HGDIOBJ old = ::SelectObject(hdc, hbm);
			WCHAR cls[16] = {};
			::GetClassNameW(hWnd, cls, _countof(cls));
			if (!wcscmp(cls, L"#32768")) {
				// a menu: its own picture (the menu animation leaves the copy that DWM keeps unfinished)
				::SendMessageW(hWnd, WM_PRINT, (WPARAM)hdc, PRF_NONCLIENT | PRF_CLIENT | PRF_ERASEBKGND | PRF_CHILDREN);
			} else if (!::PrintWindow(hWnd, hdc, PW_RENDERFULLCONTENT)) {
				::PrintWindow(hWnd, hdc, 0);
			}
			::GdiFlush();
			::SelectObject(hdc, old);

			const bool bFly = (hWnd == hFly);
			for (int y = 0; y < h; y++) {
				const int dy = rc.top + y;
				if (dy < 0 || dy >= bh) {
					continue;
				}
				for (int x = 0; x < w; x++) {
					const int dx = rc.left + x;
					if (dx < 0 || dx >= bw) {
						continue;
					}
					const DWORD c = pSrc[y * w + x] & 0x00FFFFFF;
					if (bFly && c == 0x00FF00FF) {
						continue; // the fly bar's transparent colour key (magenta)
					}
					pDstBits[dy * bw + dx] = c; // alpha 0: opaque for the renderer
				}
			}
		}
		if (hbm) {
			::DeleteObject(hbm);
		}
		::DeleteDC(hdc);
	}
}

// MPC-3D: picture split by the TV, with a renderer that draws the bitmap once over the whole window (not EVR (CP)): the pointer is
// drawn into the bitmap, then the bitmap is squeezed into one half and copied into the other, so the TV stretches each half back.
void COSD::DrawSoftSplit()
{
	CPoint pt;
	bool bPointer = false;
	const int split = m_pMainFrame->GetFSSplitSoft(pt, bPointer);
	if (!split || !m_BitmapInfo.bmBits) {
		return;
	}

	const int bw = m_BitmapInfo.bmWidth;
	const int bh = m_BitmapInfo.bmHeight;
	DWORD* const p = (DWORD*)m_BitmapInfo.bmBits;

	if (bPointer) {
		DrawSoftPointer(p, bw, bh, pt);
	}

	auto avg = [](DWORD a, DWORD b) {
		return ((a >> 1) & 0x7F7F7F7F) + ((b >> 1) & 0x7F7F7F7F) + (a & b & 0x01010101);
	};

	if (split == STEREO3D_OSDSPLIT_SBS) {
		const int half = bw / 2;
		for (int y = 0; y < bh; y++) {
			DWORD* row = p + (size_t)y * bw;
			for (int x = 0; x < half; x++) {
				row[x] = avg(row[2 * x], row[2 * x + 1]);
			}
			memcpy(row + half, row, half * sizeof(DWORD));
			for (int x = 2 * half; x < bw; x++) {
				row[x] = 0xff000000;
			}
		}
	} else {
		const int half = bh / 2;
		for (int y = 0; y < half; y++) {
			DWORD* dst = p + (size_t)y * bw;
			const DWORD* a = p + (size_t)(2 * y) * bw;
			const DWORD* b = a + bw;
			for (int x = 0; x < bw; x++) {
				dst[x] = avg(a[x], b[x]);
			}
		}
		memcpy(p + (size_t)half * bw, p, (size_t)half * bw * sizeof(DWORD));
		for (int y = 2 * half; y < bh; y++) {
			fill_u32(p + (size_t)y * bw, 0xff000000, bw);
		}
	}
}

// the arrow pointer at pt (window pixels), at the pointer size of the window's DPI. Drawn on black and on white once to recover its alpha.
void COSD::DrawSoftPointer(DWORD* pBits, int bw, int bh, CPoint pt)
{
	UINT dpi = 96;
	using PFN_GetDpiForWindow = UINT(WINAPI*)(HWND);
	static const auto pfnGetDpiForWindow = (PFN_GetDpiForWindow)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
	if (pfnGetDpiForWindow && m_pWnd) {
		dpi = std::max(96u, pfnGetDpiForWindow(m_pWnd->GetSafeHwnd()));
	}
	const int size = MulDiv(32, dpi, 96);

	if (m_iSoftPointerSize != size) {
		m_SoftPointer.clear();
		m_iSoftPointerSize = size;

		HCURSOR hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
		ICONINFO ii = {};
		m_ptSoftPointerHot.SetPoint(0, 0);
		if (::GetIconInfo(hCursor, &ii)) {
			BITMAP bm = {};
			if (::GetObjectW(ii.hbmMask, sizeof(bm), &bm) && bm.bmWidth > 0) {
				m_ptSoftPointerHot.x = MulDiv(ii.xHotspot, size, bm.bmWidth);
				m_ptSoftPointerHot.y = MulDiv(ii.yHotspot, size, bm.bmWidth); // a monochrome mask is twice as high: use the width
			}
			if (ii.hbmMask) { ::DeleteObject(ii.hbmMask); }
			if (ii.hbmColor) { ::DeleteObject(ii.hbmColor); }
		}

		BITMAPINFO bmi = {};
		bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bmi.bmiHeader.biWidth = size;
		bmi.bmiHeader.biHeight = -size; // top-down
		bmi.bmiHeader.biPlanes = 1;
		bmi.bmiHeader.biBitCount = 32;
		bmi.bmiHeader.biCompression = BI_RGB;
		HDC hdc = ::CreateCompatibleDC(nullptr);
		DWORD* pb[2] = {};
		HBITMAP hbm[2] = {};
		bool ok = !!hdc;
		for (int i = 0; ok && i < 2; i++) {
			hbm[i] = ::CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void**)&pb[i], nullptr, 0);
			if (!hbm[i] || !pb[i]) {
				ok = false;
				break;
			}
			std::fill_n(pb[i], size * size, i ? 0x00FFFFFFu : 0x00000000u);
			HGDIOBJ old = ::SelectObject(hdc, hbm[i]);
			::DrawIconEx(hdc, 0, 0, hCursor, size, size, 0, nullptr, DI_NORMAL);
			::GdiFlush();
			::SelectObject(hdc, old);
		}
		if (ok) {
			m_SoftPointer.resize((size_t)size * size);
			for (int i = 0; i < size * size; i++) {
				const DWORD b = pb[0][i]; // on black: colour * opacity
				const DWORD w = pb[1][i]; // on white: colour * opacity + 255 * (1 - opacity)
				const int transparency = std::clamp(int((w >> 8) & 0xFF) - int((b >> 8) & 0xFF), 0, 255);
				m_SoftPointer[i] = (DWORD(transparency) << 24) | (b & 0x00FFFFFF);
			}
		}
		for (HBITMAP h : hbm) {
			if (h) { ::DeleteObject(h); }
		}
		if (hdc) {
			::DeleteDC(hdc);
		}
	}

	if (m_SoftPointer.empty()) {
		return;
	}

	// over: colour = src + dst * t, transparency = t_src * t_dst (colours premultiplied; a transparent pixel has colour 0)
	const int left = pt.x - m_ptSoftPointerHot.x;
	const int top = pt.y - m_ptSoftPointerHot.y;
	for (int y = 0; y < size; y++) {
		const int dy = top + y;
		if (dy < 0 || dy >= bh) {
			continue;
		}
		for (int x = 0; x < size; x++) {
			const int dx = left + x;
			if (dx < 0 || dx >= bw) {
				continue;
			}
			const DWORD s = m_SoftPointer[y * size + x];
			const UINT t = s >> 24;
			if (t == 255) {
				continue;
			}
			DWORD& d = pBits[(size_t)dy * bw + dx];
			const UINT td = d >> 24;
			DWORD out = (DWORD)((t * td + 127) / 255) << 24;
			for (int sh = 0; sh < 24; sh += 8) {
				const UINT c = ((s >> sh) & 0xFF) + (((d >> sh) & 0xFF) * t + 127) / 255;
				out |= (DWORD)std::min(c, 255u) << sh;
			}
			d = out;
		}
	}
}

void COSD::InvalidateBitmapOSD()
{
	CAutoLock Lock(&m_Lock);

	if (!m_pMFVMB || !m_BitmapInfo.bmWidth || !m_BitmapInfo.bmHeight || !m_BitmapInfo.bmBitsPixel) {
		return;
	}

	if (GetCurrentThreadId() == ::GetWindowThreadProcessId(m_pMainFrame->GetSafeHwnd(), nullptr)) {
		UpdateHoverTip(); // the seek bar belongs to the main thread; other threads draw the last one
	}

	fill_u32(m_BitmapInfo.bmBits, 0xff000000, m_BitmapInfo.bmWidth * m_BitmapInfo.bmHeight);

	DrawMirrorWindows(); // MPC-3D: picture split by the TV

	if (m_bSeekBarVisible) {
		if (UpdateMirrorBarsRect()) {
			DrawMirrorBars(); // MPC-3D: the main window's bars
		} else {
			DrawSeekbar();
		}
	}
	if (m_bFlyBarVisible) {
		DrawFlybar();
	}

	DrawHoverTip();
	DrawMessage();
	DrawDebug();
	// MPC-3D: the 3D menu is part of the OSD bitmap
	DrawMenu3D();
	DrawSoftSplit(); // MPC-3D: last, it squeezes everything drawn above

	m_pMFVMB->SetAlphaBitmap(&m_MFVAlphaBitmap);

	m_pMainFrame->RepaintVideo(m_llSeekPos == m_llSeekStop);
}

// MPC-3D: the time under the pointer on the seek bar, or what the button under it does
bool COSD::UpdateHoverTip()
{
	CStringW text;
	CPoint pt;
	CPoint ptCursor;
	if (m_pWnd && !m_bMenu3DVisible && ::GetCursorPos(&ptCursor)) {
		CRect rcView;
		m_pWnd->GetWindowRect(&rcView);
		const int split = m_pMainFrame->GetFullscreenSplit();
		if (split || (m_bSeekBarVisible && UpdateMirrorBarsRect())) {
			// the main window's bars. Split picture: not where a menu or a dialog of the player covers them
			if (!split || ::GetAncestor(::WindowFromPoint(ptCursor), GA_ROOT) == m_pMainFrame->GetSafeHwnd()) {
				CRect rcBar;
				if (m_pMainFrame->GetSeekBar().GetHoverTip(ptCursor, text, rcBar)) {
					pt.SetPoint(ptCursor.x - rcView.left, rcBar.top - rcView.top);
				} else if (m_pMainFrame->GetToolBarCtl().GetHoverTip(ptCursor, text, rcBar)) {
					pt.SetPoint((rcBar.left + rcBar.right) / 2 - rcView.left, rcBar.top - rcView.top); // above the middle of the button
				}
			}
		} else if (m_bSeekBarVisible && m_llSeekStop > 0 && AfxGetAppSettings().fUseTimeTooltip) {
			// the OSD's own seek bar
			const CPoint p(ptCursor.x - rcView.left, ptCursor.y - rcView.top);
			const __int64 w = (__int64)m_rectSlider.Width() - SliderCursorWidth;
			if (w > 0 && m_rectSeekBar.PtInRect(p)) {
				text = ReftimeToString2(std::clamp(m_llSeekStop * (p.x - m_rectSlider.left) / w, 0ll, m_llSeekStop), false);
				pt.SetPoint(p.x, m_rectSeekBar.top);
			}
		}
	}

	CAutoLock Lock(&m_Lock);
	if (text == m_strHoverTip && (text.IsEmpty() || pt == m_ptHoverTip)) {
		return false;
	}
	m_strHoverTip = text;
	m_ptHoverTip = pt;
	return true;
}

// the pointer moved over the bar: 30 times a second at most (the bars' own refresh draws a move that is left out here)
void COSD::RefreshHoverTip()
{
	const ULONGLONG now = GetTickCount64();
	if (now - m_tHoverTip >= 33 && UpdateHoverTip()) {
		m_tHoverTip = now;
		InvalidateBitmapOSD();
	}
}

void COSD::DrawHoverTip()
{
	if (m_strHoverTip.IsEmpty() || !m_BitmapInfo.bmBits) {
		return;
	}

	LOGFONTW lf = {};
	lf.lfPitchAndFamily = DEFAULT_PITCH | FF_SWISS;
	lf.lfHeight = -m_pMainFrame->ScaleY(13);
	lf.lfQuality = ANTIALIASED_QUALITY;
	wcscpy_s(lf.lfFaceName, LF_FACESIZE, L"Segoe UI");
	CFont font;
	if (!font.CreateFontIndirectW(&lf)) {
		return;
	}
	CFont* pOldFont = m_MemDC.SelectObject(&font);

	CRect rcText;
	m_MemDC.DrawText(m_strHoverTip, &rcText, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
	CRect rc(0, 0, rcText.Width() + 2 * m_pMainFrame->ScaleX(6), rcText.Height() + 2 * m_pMainFrame->ScaleY(3));
	const int margin = m_pMainFrame->ScaleX(4);
	const int x = std::max(margin, std::min((int)m_ptHoverTip.x - rc.Width() / 2, m_rectWnd.Width() - rc.Width() - margin));
	const int y = std::max(0, (int)m_ptHoverTip.y - rc.Height() - m_pMainFrame->ScaleY(10));
	rc.MoveToXY(x, y);

	CBrush brush(RGB(43, 43, 43));
	CPen pen(PS_SOLID, 1, RGB(118, 118, 118));
	CBrush* pOldBrush = m_MemDC.SelectObject(&brush);
	CPen* pOldPen = m_MemDC.SelectObject(&pen);
	m_MemDC.Rectangle(rc);
	m_MemDC.SelectObject(pOldPen);
	m_MemDC.SelectObject(pOldBrush);

	m_MemDC.SetTextColor(RGB(255, 255, 255));
	m_MemDC.DrawText(m_strHoverTip, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	m_MemDC.SelectObject(pOldFont);
}

// MPC-3D: NVIDIA frame packing: the bars of the main window, laid out behind the exclusive fullscreen window at the same place
// (CMainFrame::FPBarsLayout). Their area of the picture, in window pixels; empty when there are none.
bool COSD::UpdateMirrorBarsRect()
{
	m_rectMirrorBars.SetRectEmpty();
	if (!m_pWnd || !(m_pMainFrame->IsD3DFullScreenMode() || m_pMainFrame->IsWinStereoScreen())) {
		return false;
	}
	std::vector<HWND> wnds;
	m_pMainFrame->GetFPMirrorBars(wnds);
	CRect rcView;
	m_pWnd->GetWindowRect(&rcView);
	for (const HWND hWnd : wnds) {
		CRect rc;
		::GetWindowRect(hWnd, &rc);
		rc.OffsetRect(-rcView.left, -rcView.top);
		m_rectMirrorBars.UnionRect(m_rectMirrorBars, rc);
	}
	m_rectMirrorBars.IntersectRect(m_rectMirrorBars, m_rectWnd);
	return !m_rectMirrorBars.IsRectEmpty();
}

// the pictures are taken on the main thread only (the bars belong to it; from another thread PrintWindow would wait for it),
// and the last ones are drawn from any other thread
void COSD::DrawMirrorBars()
{
	if (!m_pWnd || !m_BitmapInfo.bmBits) {
		return;
	}
	if (GetCurrentThreadId() == ::GetWindowThreadProcessId(m_pMainFrame->GetSafeHwnd(), nullptr)) {
		m_MirrorBarPictures.clear();
		std::vector<HWND> wnds;
		m_pMainFrame->GetFPMirrorBars(wnds);
		CRect rcView;
		m_pWnd->GetWindowRect(&rcView);
		for (const HWND hWnd : wnds) {
			CRect rc;
			::GetWindowRect(hWnd, &rc);
			const int w = rc.Width();
			const int h = rc.Height();
			if (w <= 0 || h <= 0) {
				continue;
			}
			rc.OffsetRect(-rcView.left, -rcView.top);
			BITMAPINFO bmi = {};
			bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
			bmi.bmiHeader.biWidth = w;
			bmi.bmiHeader.biHeight = -h; // top-down
			bmi.bmiHeader.biPlanes = 1;
			bmi.bmiHeader.biBitCount = 32;
			bmi.bmiHeader.biCompression = BI_RGB;
			DWORD* pSrc = nullptr;
			HDC hdc = ::CreateCompatibleDC(nullptr);
			HBITMAP hbm = ::CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, (void**)&pSrc, nullptr, 0);
			if (hbm && pSrc) {
				HGDIOBJ old = ::SelectObject(hdc, hbm);
				::PrintWindow(hWnd, hdc, 0); // GDI bars: the plain way is enough, and about 20 times faster
				::GdiFlush();
				::SelectObject(hdc, old);
				m_MirrorBarPictures.push_back({ rc, std::vector<DWORD>(pSrc, pSrc + (size_t)w * h) });
			}
			if (hbm) {
				::DeleteObject(hbm);
			}
			::DeleteDC(hdc);
		}
	}

	const int bw = m_BitmapInfo.bmWidth;
	const int bh = m_BitmapInfo.bmHeight;
	DWORD* const pDstBits = (DWORD*)m_BitmapInfo.bmBits;
	for (const auto& pic : m_MirrorBarPictures) {
		const int w = pic.rc.Width();
		const int h = pic.rc.Height();
		for (int y = 0; y < h; y++) {
			const int dy = pic.rc.top + y;
			if (dy < 0 || dy >= bh) {
				continue;
			}
			for (int x = 0; x < w; x++) {
				const int dx = pic.rc.left + x;
				if (dx >= 0 && dx < bw) {
					pDstBits[dy * bw + dx] = pic.bits[(size_t)y * w + x] & 0x00FFFFFF; // alpha 0: opaque for the renderer
				}
			}
		}
	}
}

// the deepest visible, enabled control of the bars under a point of the picture, and the point in its client pixels
HWND COSD::MirrorBarsTarget(CPoint point, CPoint& ptTarget) const
{
	std::vector<HWND> wnds;
	m_pMainFrame->GetFPMirrorBars(wnds);
	CRect rcView;
	m_pWnd->GetWindowRect(&rcView);
	const CPoint ptScreen(point.x + rcView.left, point.y + rcView.top);
	for (HWND hWnd : wnds) {
		CRect rc;
		::GetWindowRect(hWnd, &rc);
		if (!rc.PtInRect(ptScreen)) {
			continue;
		}
		for (;;) {
			CPoint pt = ptScreen;
			::ScreenToClient(hWnd, &pt);
			const HWND hChild = ::ChildWindowFromPointEx(hWnd, pt, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
			if (!hChild || hChild == hWnd) {
				break;
			}
			hWnd = hChild;
		}
		ptTarget = ptScreen;
		::ScreenToClient(hWnd, &ptTarget);
		return hWnd;
	}
	return nullptr;
}

// a button press goes to the control under the pointer; the moves while it is held and the release go to that same control
// MPC-3D: the volume slider takes the keyboard focus when it is clicked, and Windows ends an exclusive 3D fullscreen that loses the focus
static LRESULT CALLBACK KeepFocusHook(int nCode, WPARAM wParam, LPARAM lParam)
{
	if (nCode == HCBT_SETFOCUS) {
		return 1; // no
	}
	return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

void COSD::SendMirrorBarsMouse(UINT msg, UINT nFlags, CPoint point)
{
	CPoint pt;
	HWND hWnd = nullptr;
	if (msg == WM_LBUTTONDOWN) {
		hWnd = MirrorBarsTarget(point, pt);
		m_hMirrorBarsTarget = hWnd;
	} else if (m_hMirrorBarsTarget && ::IsWindow(m_hMirrorBarsTarget)) {
		hWnd = m_hMirrorBarsTarget;
		CRect rcView;
		m_pWnd->GetWindowRect(&rcView);
		pt.SetPoint(point.x + rcView.left, point.y + rcView.top);
		::ScreenToClient(hWnd, &pt);
	}
	if (msg == WM_LBUTTONUP) {
		m_hMirrorBarsTarget = nullptr;
	}
	if (hWnd) {
		// only for the press: releasing a button can leave fullscreen, which has to move the focus
		const HHOOK hHook = msg == WM_LBUTTONDOWN ? SetWindowsHookExW(WH_CBT, KeepFocusHook, nullptr, GetCurrentThreadId()) : nullptr;
		::SendMessageW(hWnd, msg, nFlags, MAKELPARAM(pt.x, pt.y));
		if (hHook) {
			UnhookWindowsHookEx(hHook);
		}
	}
}

bool COSD::IsOnShownMirrorBars(CPoint point)
{
	return m_pMFVMB && m_bSeekBarVisible && UpdateMirrorBarsRect() && m_rectMirrorBars.PtInRect(point);
}

void COSD::RefreshMirrorBars()
{
	if (m_pMFVMB && m_bSeekBarVisible && UpdateMirrorBarsRect()) {
		InvalidateBitmapOSD();
	}
}

void COSD::UpdateSeekBarPos(CPoint point)
{
	auto llSeekPos = m_llSeekStop * ((__int64)point.x - m_rectSlider.left) / ((__int64)m_rectSlider.Width() - SliderCursorWidth);
	llSeekPos = std::clamp(llSeekPos, 0ll, m_llSeekStop);

	if (llSeekPos != m_llSeekPos) {
		if (AfxGetAppSettings().fFastSeek ^ (GetKeyState(VK_SHIFT) < 0)) {
			m_pMainFrame->GetClosestKeyFrame(llSeekPos);
		}

		if (m_pWnd) {
			m_pMainFrame->SeekTo(llSeekPos);
		}
	}
}

bool COSD::OnMouseMove(UINT nFlags, CPoint point)
{
	bool bRet = false;

	if (m_pMFVMB) {
		const bool bMirror = UpdateMirrorBarsRect(); // MPC-3D: the main window's bars in place of the seek bar
		if (bMirror && m_hMirrorBarsTarget && (nFlags & MK_LBUTTON)) {
			SendMirrorBarsMouse(WM_MOUSEMOVE, nFlags, point); // dragging the position or the volume
			return true;
		}
		if (bMirror && m_rectMirrorBars.PtInRect(point)) {
			if (!m_bSeekBarVisible) {
				if (m_pMainFrame->IsD3DFullScreenMode()) {
					m_pMainFrame->m_pFullscreenWnd->SetCursor(IDC_ARROW);
				} else {
					SetCursor(LoadCursorW(nullptr, IDC_ARROW));
				}
				m_bSeekBarVisible = true;
				InvalidateBitmapOSD();
			} else {
				RefreshHoverTip();
			}
			return true;
		}
		if (m_bCursorMoving && !bMirror) {
			bRet = true;
			UpdateSeekBarPos(point);
			InvalidateBitmapOSD();
		} else if (!bMirror && m_rectSeekBar.PtInRect(point)) {
			bRet = true;
			if (!m_bSeekBarVisible) {
				if (m_pMainFrame->IsD3DFullScreenMode()) {
					m_pMainFrame->m_pFullscreenWnd->SetCursor(IDC_HAND);
				} else {
					SetCursor(LoadCursorW(nullptr, IDC_HAND));
				}
				m_bSeekBarVisible = true;
				InvalidateBitmapOSD();
			} else {
				RefreshHoverTip();
			}
		} else if (m_rectFlyBar.PtInRect(point)) {
			bRet = true;
			if (!m_bFlyBarVisible) {
				if (m_pMainFrame->IsD3DFullScreenMode()) {
					m_pMainFrame->m_pFullscreenWnd->SetCursor(IDC_ARROW);
				} else {
					SetCursor(LoadCursorW(nullptr, IDC_ARROW));
				}
				m_bFlyBarVisible = true;
				InvalidateBitmapOSD();
			} else {
				if (!m_bMouseOverExitButton && m_rectExitButton.PtInRect(point)) {
					m_bMouseOverExitButton	= true;
					m_bMouseOverCloseButton	= false;
					InvalidateBitmapOSD();
				} else if (!m_bMouseOverCloseButton && m_rectCloseButton.PtInRect(point)) {
					m_bMouseOverExitButton	= false;
					m_bMouseOverCloseButton	= true;
					InvalidateBitmapOSD();
				} else if ((m_bMouseOverCloseButton && !m_rectCloseButton.PtInRect(point)) || (m_bMouseOverExitButton && !m_rectExitButton.PtInRect(point))) {
					m_bMouseOverExitButton	= false;
					m_bMouseOverCloseButton	= false;
					InvalidateBitmapOSD();
				}

				if (m_rectCloseButton.PtInRect(point) || m_rectExitButton.PtInRect(point)) {
					if (m_pMainFrame->IsD3DFullScreenMode()) {
						m_pMainFrame->m_pFullscreenWnd->SetCursor(IDC_HAND);
					} else {
						SetCursor(LoadCursorW(nullptr, IDC_HAND));
					}
				} else {
					if (m_pMainFrame->IsD3DFullScreenMode()) {
						m_pMainFrame->m_pFullscreenWnd->SetCursor(IDC_ARROW);
					} else {
						SetCursor(LoadCursorW(nullptr, IDC_ARROW));
					}
				}
			}
		} else if (m_bSeekBarVisible || m_bFlyBarVisible) {
			OnMouseLeave();
		}
	}

	return bRet;
}

void COSD::OnMouseLeave()
{
	if (m_pMainFrame->IsD3DFullScreenMode()) {
		m_pMainFrame->m_pFullscreenWnd->SetCursor(IDC_ARROW);
	} else {
		SetCursor(LoadCursorW(nullptr, IDC_ARROW));
	}

	if (m_hMirrorBarsTarget) {
		// MPC-3D: the pointer left the picture with the button held on one of the bars: end that click without acting on it
		if (::IsWindow(m_hMirrorBarsTarget)) {
			if (::GetCapture() == m_hMirrorBarsTarget) {
				::ReleaseCapture();
			}
			::SendMessageW(m_hMirrorBarsTarget, WM_CANCELMODE, 0, 0);
		}
		m_hMirrorBarsTarget = nullptr;
	}

	const bool bHideBars = (m_pMFVMB && (m_bSeekBarVisible || m_bFlyBarVisible));

	m_bCursorMoving			= false;
	m_bSeekBarVisible		= false;
	m_bFlyBarVisible		= false;
	m_bMouseOverExitButton	= false;
	m_bMouseOverCloseButton	= false;

	if (bHideBars) {
		// Add new timer for removing any messages
		if (m_pWnd) {
			StartTimer(1000);
		}
		InvalidateBitmapOSD();
	}
}

bool COSD::OnLButtonDown(UINT nFlags, CPoint point)
{
	bool bRet = false;

	m_hMirrorBarsTarget = nullptr; // MPC-3D: a control that had the mouse capture got its release directly: forget it

	if (m_pMFVMB) {
		if (UpdateMirrorBarsRect()) {
			// MPC-3D: the main window's bars in place of the seek bar
			if (m_rectMirrorBars.PtInRect(point)) {
				m_bSeekBarVisible = true;
				SendMirrorBarsMouse(WM_LBUTTONDOWN, nFlags, point);
				InvalidateBitmapOSD();
				return true;
			}
			return m_rectExitButton.PtInRect(point) || m_rectCloseButton.PtInRect(point);
		}
		if (m_rectCursor.PtInRect(point)) {
			m_bCursorMoving		= true;
			bRet				= true;
		} else if (m_rectExitButton.PtInRect(point) || m_rectCloseButton.PtInRect(point)) {
			bRet				= true;
		} else if (m_rectSeekBar.PtInRect(point)) {
			m_bSeekBarVisible	= true;
			bRet				= true;
			UpdateSeekBarPos(point);
		}
	}

	return bRet;
}

bool COSD::OnLButtonUp(UINT nFlags, CPoint point)
{
	bool bRet = false;

	if (m_pMFVMB) {
		m_bCursorMoving = false;

		if (m_hMirrorBarsTarget) {
			SendMirrorBarsMouse(WM_LBUTTONUP, nFlags, point); // MPC-3D: the release goes to the control that got the press
			InvalidateBitmapOSD();
			return true;
		}

		if (m_rectFlyBar.PtInRect(point)) {
			if (m_rectExitButton.PtInRect(point)) {
				m_pMainFrame->PostMessageW(WM_COMMAND, ID_FILE_EXIT);
			}

			if (m_rectCloseButton.PtInRect(point)) {
				m_pMainFrame->PostMessageW(WM_COMMAND, ID_FILE_CLOSEPLAYLIST);
			}
		}

		bRet = UpdateMirrorBarsRect() ? !!m_rectMirrorBars.PtInRect(point) : (m_rectCursor.PtInRect(point) || m_rectSeekBar.PtInRect(point));
	}

	return bRet;
}

__int64 COSD::GetPos() const
{
	return m_llSeekPos;
}

__int64 COSD::GetRange() const
{
	return m_llSeekStop;
}

void COSD::SetPos(__int64 pos)
{
	SetPosAndRange(pos, m_llSeekStop);
}

void COSD::SetRange(__int64 stop)
{
	SetPosAndRange(m_llSeekPos, stop);
}

void COSD::SetPosAndRange(__int64 pos, __int64 stop)
{
	const auto bUpdateSeekBar = (m_bSeekBarVisible && (m_llSeekPos != pos || m_llSeekStop != stop));
	m_llSeekPos = pos;
	m_llSeekStop = stop;
	if (bUpdateSeekBar) {
		InvalidateBitmapOSD();
	}
}

void COSD::ClearMessage(bool hide)
{
	CAutoLock Lock(&m_Lock);

	if (m_bSeekBarVisible || m_bFlyBarVisible) {
		if (m_pMFVMB && !hide && m_nMessagePos != OSD_NOMESSAGE) {
			// MPC-3D: the bars stay, the message goes
			m_nMessagePos = OSD_NOMESSAGE;
			InvalidateBitmapOSD();
		}
		return;
	}

	if (!hide) {
		m_nMessagePos = OSD_NOMESSAGE;
	}

	if (m_pMFVMB && m_bMenu3DVisible) {
		// keep the 3D menu, only the message goes
		InvalidateBitmapOSD();
		return;
	}

	if (m_pMFVMB) {
		m_pMFVMB->ClearAlphaBitmap();
		DLog(L"IMFVideoMixerBitmap::ClearAlphaBitmap");
		m_pMainFrame->RepaintVideo(); //???
	} else if (m_pMVTO) {
		m_pMVTO->OsdClearMessage();
	} else if (::IsWindow(m_hWnd) && IsWindowVisible()) {
		PostMessageW(WM_OSD_HIDE);
	}
}

void COSD::DisplayMessage(
	OSD_MESSAGEPOS nPos,
	LPCWSTR strMsg,
	int nDuration/* = 5000*/,
	const bool bPeriodicallyDisplayed/* = false*/,
	const int FontSize/* = 0*/,
	LPCWSTR OSD_Font/* = nullptr*/)
{
	if (!m_bShowMessage) {
		return;
	}

	const CAppSettings& s = AfxGetAppSettings();

	if (m_pMFVMB) {
		if (bPeriodicallyDisplayed && !m_bPeriodicallyDisplayed && m_bTimerStarted) {
			return;
		}

		if (nPos != OSD_DEBUG) {
			m_nMessagePos = nPos;
			m_strMessage  = strMsg;
		} else {
			m_debugMessages.emplace_back(strMsg);
			if (m_debugMessages.size() > 20) {
				m_debugMessages.pop_front();
			}
			nDuration = -1;
		}

		m_FontSize = FontSize ? std::clamp(FontSize, 8, 40) : s.nOSDSize;
		if (OSD_Font) {
			m_OSD_Font = OSD_Font;
		} else {
			m_OSD_Font = s.strOSDFont;
		}

		if (m_OSD_FontCashed != m_OSD_Font
				|| m_FontSizeCashed != m_FontSize
				|| m_bFontAACashed != s.bOSDFontAA
				|| !m_MainFont.GetSafeHandle()) {
			CreateFontInternal();
		}

		m_OSD_FontCashed = m_OSD_Font;
		m_FontSizeCashed = m_FontSize;
		m_bFontAACashed = s.bOSDFontAA;

		if (m_pWnd) {
			EndTimer();
			if (nDuration != -1) {
				StartTimer(nDuration);
			}
		}

		m_bPeriodicallyDisplayed = bPeriodicallyDisplayed;

		InvalidateBitmapOSD();
	} else if (m_pMVTO) {
		m_pMVTO->OsdDisplayMessage(strMsg, nDuration);
	} else if (m_pWnd) {
		if (bPeriodicallyDisplayed && !m_bPeriodicallyDisplayed && m_bTimerStarted) {
			return;
		}

		if (nPos != OSD_DEBUG) {
			m_nMessagePos = nPos;
			m_strMessage  = strMsg;
		}

		m_FontSize = FontSize ? std::clamp(FontSize, 8, 40) : s.nOSDSize;
		if (OSD_Font) {
			m_OSD_Font = OSD_Font;
		} else {
			m_OSD_Font = s.strOSDFont;
		}

		EndTimer();
		if (nDuration != -1) {
			StartTimer(nDuration);
		}

		SetWindowPos(m_pWndInsertAfter, 0, 0, 0, 0, m_nDEFFLAGS | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
		//PostMessageW(WM_OSD_DRAW);
		DrawWnd();

		m_bPeriodicallyDisplayed = bPeriodicallyDisplayed;
	}
}

void COSD::DebugMessage(LPCWSTR format, ...)
{
	CString tmp;
	va_list argList;
	va_start(argList, format);
	tmp.FormatV(format, argList);
	va_end(argList);

	DisplayMessage(OSD_DEBUG, tmp);
}

void COSD::HideMessage(bool hide)
{
	if (m_pMFVMB) {
		if (hide) {
			ClearMessage(true);
		} else {
			InvalidateBitmapOSD();
		}
	} else {
		if (hide) {
			ClearMessage(true);
		} else {
			if (!m_strMessage.IsEmpty()) {
				SetWindowPos(m_pWndInsertAfter, 0, 0, 0, 0, m_nDEFFLAGS | SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
			}
			//PostMessageW(WM_OSD_DRAW);
			DrawWnd();
		}
	}
}

BOOL COSD::PreTranslateMessage(MSG* pMsg)
{
	if (m_pWnd) {
		switch (pMsg->message) {
			case WM_LBUTTONDOWN :
			case WM_LBUTTONDBLCLK :
			case WM_MBUTTONDOWN :
			case WM_MBUTTONUP :
			case WM_MBUTTONDBLCLK :
			case WM_RBUTTONDOWN :
			case WM_RBUTTONUP :
			case WM_RBUTTONDBLCLK :
				m_pWnd->SetFocus();
				break;
		}
	}

	return CWnd::PreTranslateMessage(pMsg);
}

BOOL COSD::PreCreateWindow(CREATESTRUCT& cs)
{
	if (!CWnd::PreCreateWindow(cs)) {
		return FALSE;
	}

	cs.style &= ~WS_BORDER;

	return TRUE;
}

BOOL COSD::OnEraseBkgnd(CDC* pDC)
{
	return TRUE;
}

void COSD::OnPaint()
{
	CPaintDC dc(this);

	//PostMessageW(WM_OSD_DRAW);
	DrawWnd();
}

void COSD::DrawWnd()
{
	CAutoLock Lock(&m_Lock);

	if (m_nMessagePos == OSD_NOMESSAGE) {
		if (IsWindowVisible()) {
			ShowWindow(SW_HIDE);
		}
		return;
	}

	if (!IsWindowVisible() || !m_pWnd || m_OSDType != OSD_TYPE_GDI || m_strMessage.IsEmpty()) {
		return;
	}

	const CAppSettings& s = AfxGetAppSettings();

	if (m_MainWndRectCashed == m_MainWndRect
			&& m_strMessageCashed == m_strMessage
			&& m_nMessagePosCashed == m_nMessagePos
			&& m_OSD_FontCashed == m_OSD_Font
			&& m_FontSizeCashed == m_FontSize
			&& m_bFontAACashed == s.bOSDFontAA) {
		return;
	}

	m_MainWndRectCashed = m_MainWndRect;
	m_strMessageCashed = m_strMessage;
	m_nMessagePosCashed = m_nMessagePos;

	if (m_OSD_FontCashed != m_OSD_Font
			|| m_FontSizeCashed != m_FontSize
			|| m_bFontAACashed != s.bOSDFontAA
			|| !m_MainFont.GetSafeHandle()) {
		CreateFontInternal();
	}

	m_OSD_FontCashed = m_OSD_Font;
	m_FontSizeCashed = m_FontSize;
	m_bFontAACashed = s.bOSDFontAA;

	CClientDC dc(this);

	CDC temp_DC;
	temp_DC.CreateCompatibleDC(&dc);
	CBitmap temp_BM;
	temp_BM.CreateCompatibleBitmap(&temp_DC, m_MainWndRect.Width(), m_MainWndRect.Height());
	CBitmap* temp_pOldBmt = temp_DC.SelectObject(&temp_BM);

	temp_DC.SelectObject(m_MainFont);

	LONG messageWidth = 0;
	if (m_strMessage.Find(L'\n') == -1) {
		messageWidth = temp_DC.GetTextExtent(m_strMessage).cx;
	} else {
		std::list<CString> strings;
		ExplodeEsc(m_strMessage, strings, L'\n');
		for (const auto& str : strings) {
			messageWidth = std::max(messageWidth, temp_DC.GetTextExtent(str).cx);
		}
	}

	CRect rectText;
	temp_DC.DrawText(m_strMessage, &rectText, DT_CALCRECT | DT_NOPREFIX);
	rectText.right = messageWidth;
	rectText.InflateRect(0, 0, 10, 10);

	CRect rectMessages;
	switch (m_nMessagePos) {
		case OSD_TOPLEFT :
			rectMessages = CRect(0, 0, std::min((rectText.right + 10), (LONG)m_MainWndRect.Width() - 20), std::min((rectText.bottom + 2), (LONG)m_MainWndRect.Height() - 20));
			break;
		case OSD_TOPRIGHT :
		default :
			const int imax = std::max(0, m_MainWndRect.Width() - rectText.Width() - 30);
			rectMessages = CRect(imax, 0, (m_MainWndRect.Width() - 20) + imax, std::min((rectText.bottom + 2), (LONG)m_MainWndRect.Height() - 20));
			break;
	}

	temp_DC.SelectObject(temp_pOldBmt);
	temp_BM.DeleteObject();
	temp_DC.DeleteDC();

	CRect wr(m_MainWndRect.left + 10 + rectMessages.left, m_MainWndRect.top + 10, rectMessages.Width() - rectMessages.left, rectMessages.Height());
	if (SysVersion::IsWin8orLater()) {
		wr.left	-= m_MainWndRect.left;
		wr.top	-= m_MainWndRect.top;
	}
	SetWindowPos(nullptr, wr.left, wr.top, wr.right, wr.bottom, m_nDEFFLAGS | SWP_NOZORDER);

	CRect rcBar;
	GetClientRect(&rcBar);

	CDC mdc;
	mdc.CreateCompatibleDC(&dc);
	CBitmap bm;
	bm.CreateCompatibleBitmap(&dc, rcBar.Width(), rcBar.Height());
	CBitmap* pOldBm = mdc.SelectObject(&bm);
	mdc.SetBkMode(TRANSPARENT);

	mdc.SelectObject(m_MainFont);

	GradientFill(&mdc, &rcBar);

	const UINT uFormat = DT_LEFT | DT_TOP | DT_END_ELLIPSIS | DT_NOPREFIX;

	CRect r;

	if (s.bOSDFontShadow) {
		r			= rcBar;
		r.left		= 12;
		r.top		= 7;
		r.bottom	+= rectText.Height();

		mdc.SetTextColor(RGB(16, 24, 32));
		mdc.DrawText(m_strMessage, &r, uFormat);
	}

	r			= rcBar;
	r.left		= 10;
	r.top		= 5;
	r.bottom	+= rectText.Height();

	mdc.SetTextColor(s.clrFontABGR);
	mdc.DrawText(m_strMessage, &r, uFormat);

	dc.BitBlt(0, 0, rcBar.Width(), rcBar.Height(), &mdc, 0, 0, SRCCOPY);

	mdc.SelectObject(pOldBm);
	bm.DeleteObject();
	mdc.DeleteDC();
}

void COSD::SetChapterBag(CComPtr<IDSMChapterBag>& pCB)
{
	CAutoLock lock(&m_CBLock);

	if (pCB) {
		m_pChapterBag = pCB;
	}
}

void COSD::RemoveChapters()
{
	CAutoLock lock(&m_CBLock);
	m_pChapterBag.Release();
}

void COSD::OverrideDPI(int dpix, int dpiy)
{
	CDPI::OverrideDPI(dpix, dpiy);

	UpdateButtonImages();

	m_FontSizeCashed = 0;
	DrawWnd();
}

bool COSD::UpdateButtonImages()
{
	if (m_pMainFrame->m_svgFlybar.IsLoad()) {
		int w = 0;
		int h = ScaleY(AfxGetAppSettings().iToolbarSize);
		if (h != m_externalFlyBarHeight) {
			m_externalFlyBarHeight = h;
			if (HBITMAP hBitmap = m_pMainFrame->m_svgFlybar.Rasterize(w, h)) {
				if (w == h * 25) {
					SAFE_DELETE(m_pButtonImages);
					m_pButtonImages = DNew CImageList();
					m_pButtonImages->Create(h, h, ILC_COLOR32 | ILC_MASK, 1, 0);
					ImageList_Add(m_pButtonImages->GetSafeHandle(), hBitmap, nullptr);

					m_nButtonHeight = h;
				}
				DeleteObject(hBitmap);
			}

			if (m_pButtonImages) {
				return true;
			}
		}
	}

	return false;
}

void COSD::GradientFill(CDC* pDc, CRect* rc)
{
	const CAppSettings& s = AfxGetAppSettings();

	int R, G, B, R1, G1, B1, R_, G_, B_, R1_, G1_, B1_;
	R   = GetRValue(s.clrGrad1ABGR);
	G   = GetGValue(s.clrGrad1ABGR);
	B   = GetBValue(s.clrGrad1ABGR);
	R1  = GetRValue(s.clrGrad2ABGR);
	G1  = GetGValue(s.clrGrad2ABGR);
	B1  = GetBValue(s.clrGrad2ABGR);
	R_  = std::min(R + 32, 255);
	R1_ = std::min(R1 + 32, 255);
	G_  = std::min(G + 32, 255);
	G1_ = std::min(G1 + 32, 255);
	B_  = std::min(B + 32, 255);
	B1_ = std::min(B1 + 32, 255);

	int nOSDTransparent	= s.nOSDTransparent;
	int nOSDBorder		= s.nOSDBorder;

	GRADIENT_RECT gr = {0, 1};
	TRIVERTEX tv[2] = {
		{rc->left, rc->top, R * 256, G * 256, B * 256, nOSDTransparent * 256},
		{rc->right, rc->bottom, R1 * 256, G1 * 256, B1 * 256, nOSDTransparent * 256},
	};
	pDc->GradientFill(tv, 2, &gr, 1, GRADIENT_FILL_RECT_V);

	if (nOSDBorder > 0) {
		TRIVERTEX tv2[2] = {
			{rc->left, rc->top, R_ * 256, G_ * 256, B_ * 256, nOSDTransparent * 256},
			{rc->left + nOSDBorder, rc->bottom, R1_ * 256, G1_ * 256, B1_ * 256, nOSDTransparent * 256},
		};
		pDc->GradientFill(tv2, 2, &gr, 1, GRADIENT_FILL_RECT_V);

		TRIVERTEX tv3[2] = {
			{rc->right, rc->top, R_ * 256, G_ * 256, B_ * 256, nOSDTransparent * 256},
			{rc->right - nOSDBorder, rc->bottom, R1_ * 256, G1_ * 256, B1_ * 256, nOSDTransparent * 256},
		};
		pDc->GradientFill(tv3, 2, &gr, 1, GRADIENT_FILL_RECT_V);

		TRIVERTEX tv4[2] = {
			{rc->left, rc->top, R_ * 256, G_ * 256, B_ * 256, nOSDTransparent * 256},
			{rc->right, rc->top + nOSDBorder, R_ * 256, G_ * 256, B_ * 256, nOSDTransparent * 256},
		};
		pDc->GradientFill(tv4, 2, &gr, 1, GRADIENT_FILL_RECT_V);

		TRIVERTEX tv5[2] = {
			{rc->left, rc->bottom, R1_ * 256, G1_ * 256, B1_ * 256, nOSDTransparent * 256},
			{rc->right, rc->bottom - nOSDBorder, R1_ * 256, G1_ * 256, B1_ * 256, nOSDTransparent * 256},
		};
		pDc->GradientFill(tv5, 2, &gr, 1, GRADIENT_FILL_RECT_V);
	}
}

void COSD::CreateFontInternal()
{
	if (m_MainFont.GetSafeHandle()) {
		m_MainFont.DeleteObject();
	}

	LOGFONTW lf = {};
	lf.lfPitchAndFamily = DEFAULT_PITCH | FF_MODERN;
	lf.lfHeight = -PointsToPixels(m_FontSize);
	lf.lfQuality = AfxGetAppSettings().bOSDFontAA ? ANTIALIASED_QUALITY : NONANTIALIASED_QUALITY;
	wcscpy_s(lf.lfFaceName, LF_FACESIZE, m_OSD_Font);

	m_MainFont.CreateFontIndirectW(&lf);
}

void COSD::StartTimer(const UINT nTimerDurarion)
{
	EndTimer();

	if (m_pWnd) {
		m_pWnd->SetTimer((UINT_PTR)this, nTimerDurarion,
			[](HWND hWnd, UINT nMsg, UINT_PTR nIDEvent, DWORD dwTime) {
				if (auto pOSD = reinterpret_cast<COSD*>(nIDEvent)) {
					pOSD->ClearMessage();
					pOSD->EndTimer();
				}
			});
		m_bTimerStarted = true;
	}
}

void COSD::EndTimer()
{
	if (m_bTimerStarted) {
		if (m_pWnd) {
			m_pWnd->KillTimer(reinterpret_cast<UINT_PTR>(this));
		}
		m_bTimerStarted = false;
	}
}

// MPC-3D: menu inside the frame packed 3D picture (drawn into the OSD bitmap, so it appears in both eyes)

// Shows (or updates) the menu: the first level and the open flyouts, and the wanted top-left of the first level
// (-1: centred). Called on the main thread; the bitmap is redrawn at once.
void COSD::SetMenu3D(const std::vector<OSDMenu3DPanel>& panels, CPoint pt)
{
	{
		CAutoLock Lock(&m_Lock);
		m_ptMenu3D = pt;
		m_Menu3DPanels = panels;
		m_bMenu3DVisible = !panels.empty();
	}
	InvalidateBitmapOSD();
}

// Removes the menu. If nothing else is on the OSD the alpha bitmap is cleared and the video repainted.
void COSD::ClearMenu3D()
{
	bool bHasOther = false;
	{
		CAutoLock Lock(&m_Lock);
		if (!m_bMenu3DVisible) {
			return;
		}
		m_bMenu3DVisible = false;
		m_Menu3DPanels.clear();
		m_Menu3DFirst.clear();
		m_Menu3DFirstKey.clear();
		m_Menu3DItemRects.clear();
		m_Menu3DPanelRects.clear();
		bHasOther = m_bSeekBarVisible || m_bFlyBarVisible || m_nMessagePos != OSD_NOMESSAGE;
	}
	if (bHasOther) {
		InvalidateBitmapOSD();
	} else if (m_pMFVMB) {
		m_pMFVMB->ClearAlphaBitmap();
		m_pMainFrame->RepaintVideo();
	}
}

// Draws the menu boxes into the OSD bitmap (m_MemDC) and records the rect of each box and visible line for HitTestMenu3D.
// The boxes are painted with the code of the normal popup menu (CMenuEx), so they look the same, but no window is opened: any
// window over the exclusive 3D screen would end the 3D.
// The first level opens at the click point; each open submenu is a flyout beside the line that opened it (on the left when there
// is no room on the right). A box longer than the picture shows a window of lines that follows the highlight. The OSD bitmap is
// drawn by the renderer in both eyes.
void COSD::DrawMenu3D()
{
	m_Menu3DItemRects.clear();
	m_Menu3DPanelRects.clear();
	if (!m_bMenu3DVisible || m_Menu3DPanels.empty()) {
		return;
	}

	const int border = 4;
	const int W = m_rectWnd.Width();
	const int H = m_rectWnd.Height();

	m_Menu3DFirst.resize(m_Menu3DPanels.size(), 0);
	m_Menu3DFirstKey.resize(m_Menu3DPanels.size(), 0);

	CRect rcParentBox, rcParentSel;
	for (size_t k = 0; k < m_Menu3DPanels.size(); k++) {
		const auto& panel = m_Menu3DPanels[k];
		if (panel.lines.empty()) {
			break;
		}
		const int count = (int)panel.lines.size();

		int itemW = 0;
		std::vector<int> heights;
		for (const auto& line : panel.lines) {
			const CSize size = CMenuEx::MeasurePicture(line.text, line.bSeparator, line.bSubMenu);
			itemW = std::max(itemW, (int)size.cx);
			heights.emplace_back(size.cy);
		}
		auto sum = [&heights](int from, int to) {
			return std::accumulate(heights.cbegin() + from, heights.cbegin() + to, 0);
		};

		// as many lines as fit in the picture; the highlighted one is kept visible
		const int room = std::max(H - border * 2, 1);
		if (m_Menu3DFirstKey[k] != panel.key) {
			m_Menu3DFirstKey[k] = panel.key;
			m_Menu3DFirst[k] = 0;
		}
		int first = std::clamp(m_Menu3DFirst[k], 0, count - 1);
		if (panel.nSel >= 0 && panel.nSel < count) {
			first = std::min(first, panel.nSel);
			while (first < panel.nSel && sum(first, panel.nSel + 1) > room) {
				first++;
			}
		}
		while (first > 0 && sum(first - 1, count) <= room) {
			first--; // no empty space at the end
		}
		int last = first + 1;
		while (last < count && sum(first, last + 1) <= room) {
			last++;
		}
		m_Menu3DFirst[k] = first;

		const int boxW = std::min(itemW + border * 2, W);
		const int boxH = std::min(sum(first, last) + border * 2, H);
		CRect rcBox;
		if (k == 0) {
			rcBox.left = (W - boxW) / 2;
			rcBox.top = (H - boxH) / 2;
			if (m_ptMenu3D.x >= 0 && m_ptMenu3D.y >= 0) {
				// open at the click point like a normal popup menu, kept inside the picture
				rcBox.left = m_ptMenu3D.x;
				rcBox.top = m_ptMenu3D.y;
			}
		} else {
			// flyout: beside the parent box, its first line level with the line that opened it
			rcBox.left = rcParentBox.right - border;
			if (rcBox.left + boxW > W) {
				rcBox.left = rcParentBox.left - boxW + border;
			}
			rcBox.top = rcParentSel.top - border;
		}
		rcBox.left = std::clamp((int)rcBox.left, 0, std::max(0, W - boxW));
		rcBox.top = std::clamp((int)rcBox.top, 0, std::max(0, H - boxH));
		rcBox.right = rcBox.left + boxW;
		rcBox.bottom = rcBox.top + boxH;
		m_Menu3DPanelRects.push_back(rcBox);
		CMenuEx::DrawPictureFrame(m_MemDC, rcBox);

		rcParentSel.SetRectEmpty();
		CRect rcLine(rcBox.left + border, rcBox.top + border, rcBox.right - border, rcBox.top + border);
		for (int i = first; i < last; i++) {
			const auto& line = panel.lines[i];
			rcLine.top = rcLine.bottom;
			rcLine.bottom += heights[i];
			m_Menu3DItemRects.push_back({ (int)k, i, rcLine });
			if (i == panel.nSel) {
				rcParentSel = rcLine;
			}
			CMenuEx::DrawPicture(m_MemDC, rcLine, line.text, line.bSeparator, line.bSubMenu, i == panel.nSel, line.bChecked, line.bRadio, !line.bEnabled);
		}

		// opaque for the renderer (alpha 0) whatever GDI left in the alpha byte, except the rounded corners
		::GdiFlush();
		if (m_BitmapInfo.bmBits) {
			DWORD* const pBits = (DWORD*)m_BitmapInfo.bmBits;
			const int bw = m_BitmapInfo.bmWidth;
			CRect rc;
			rc.IntersectRect(rcBox, CRect(0, 0, bw, m_BitmapInfo.bmHeight));
			const int r = SysVersion::IsWin11orLater() ? 6 : 0;
			for (int y = rc.top; y < rc.bottom; y++) {
				for (int x = rc.left; x < rc.right; x++) {
					DWORD& px = pBits[(size_t)y * bw + x];
					const int cx = r - std::min(x - (int)rcBox.left, (int)rcBox.right - 1 - x);
					const int cy = r - std::min(y - (int)rcBox.top, (int)rcBox.bottom - 1 - y);
					px = (cx > 0 && cy > 0 && cx * cx + cy * cy > r * r) ? 0xFF000000 : (px & 0x00FFFFFF);
				}
			}
		}

		if (rcParentSel.IsRectEmpty()) {
			break; // nothing highlighted here: no flyout can hang from it
		}
		rcParentBox = rcBox;
	}
}

// The box and line under pt (video window client coordinates). Only drawn lines can be hit; the deepest box wins.
bool COSD::HitTestMenu3D(CPoint pt, int& level, int& idx)
{
	CAutoLock Lock(&m_Lock);
	level = -1;
	idx = -1;
	if (!m_bMenu3DVisible) {
		return false;
	}
	for (int k = (int)m_Menu3DPanelRects.size() - 1; k >= 0; k--) {
		if (m_Menu3DPanelRects[k].PtInRect(pt)) {
			level = k;
			for (const auto& item : m_Menu3DItemRects) {
				if (item.level == k && item.rc.PtInRect(pt)) {
					idx = item.idx;
					break;
				}
			}
			return true;
		}
	}
	return false;
}
