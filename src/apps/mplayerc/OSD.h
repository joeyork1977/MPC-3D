/*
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

#include <d3d9.h>
#include <evr9.h>
#include <mvrInterfaces.h>
#include <HighDPI.h>
#include "DSUtil/DSMPropertyBag.h"

// MPC-3D: one line of the menu drawn inside the frame packed 3D picture
struct OSDMenu3DLine {
	CString text;                     // as in the menu: with & and the shortcut after a tab
	bool bChecked = false;
	bool bRadio = false;              // the check mark is a dot
	bool bEnabled = true;
	bool bSubMenu = false;
	bool bSeparator = false;
};

// MPC-3D: one box of that menu: the first level, then one flyout per open submenu
struct OSDMenu3DPanel {
	std::vector<OSDMenu3DLine> lines;
	int nSel = -1;                    // highlighted line, -1: none
	UINT_PTR key = 0;                 // the menu it shows (a new menu at the same level starts scrolled to the top)
};

enum OSD_COLORS {
	OSD_TRANSPARENT,
	OSD_BACKGROUND,
	OSD_BORDER,
	OSD_TEXT,
	OSD_BAR,
	OSD_CURSOR,
	OSD_DEBUGCLR,
	OSD_LAST
};

enum OSD_MESSAGEPOS {
	OSD_NOMESSAGE,
	OSD_TOPLEFT,
	OSD_TOPRIGHT,
	OSD_DEBUG,
};

enum OSD_TYPE {
	OSD_TYPE_NONE,
	OSD_TYPE_BITMAP,
	OSD_TYPE_MADVR,
	OSD_TYPE_GDI
};

class CMainFrame;

class COSD : public CWnd, public CDPI
{
	enum :int {
		IMG_EXIT    = 0,
		IMG_EXIT_A  = 1,
		IMG_CLOSE   = 23,
		IMG_CLOSE_A = 24,
	};

	CComPtr<IMFVideoMixerBitmap> m_pMFVMB;
	CComPtr<IMadVRTextOsd>       m_pMVTO;

	CMainFrame*			m_pMainFrame;
	CWnd*				m_pWnd = nullptr;

	CCritSec			m_Lock;
	CDC					m_MemDC;
	MFVideoAlphaBitmap	m_MFVAlphaBitmap = {};
	BITMAP				m_BitmapInfo;

	CString	m_OSD_Font;
	int		m_FontSize = 0;

	CFont	m_MainFont;
	CPen	m_penBorder;
	CBrush	m_brushCursor;
	CBrush	m_brushBack;
	CBrush	m_brushBar;
	CBrush	m_brushBar2;
	CBrush	m_brushChapter;
	CPen	m_debugPenBorder;
	CBrush	m_debugBrushBack;

	CRect	m_rectWnd;

	CRect	m_rectFlyBar;
	CRect	m_rectCloseButton;
	CRect	m_rectExitButton;

	CImageList *m_pButtonImages = nullptr;
	int		m_nButtonHeight = 0;
	int		m_externalFlyBarHeight = 0;

	bool	m_bCursorMoving   = false;
	bool	m_bSeekBarVisible = false;
	bool	m_bFlyBarVisible  = false;
	bool	m_bMouseOverCloseButton = false;
	bool	m_bMouseOverExitButton  = false;

	bool	m_bShowMessage = true;

	CRect	m_MainWndRect;

	const CWnd*		m_pWndInsertAfter;

	OSD_TYPE		m_OSDType = OSD_TYPE_NONE;

	CString			m_strMessage;
	OSD_MESSAGEPOS	m_nMessagePos = OSD_NOMESSAGE;
	std::list<CString> m_debugMessages;

	// MPC-3D: menu drawn into the OSD bitmap (frame packed 3D, where popup menus can't be shown)
	struct Menu3DItemRect { int level; int idx; CRect rc; };
	bool                    m_bMenu3DVisible = false;
	std::vector<OSDMenu3DPanel> m_Menu3DPanels;
	std::vector<int>        m_Menu3DFirst;               // first shown line of each panel (long menus scroll)
	std::vector<UINT_PTR>   m_Menu3DFirstKey;            // the menu each m_Menu3DFirst belongs to
	CPoint                  m_ptMenu3D = { -1, -1 };  // top-left wanted by the caller (the click point), -1: centered
	std::vector<Menu3DItemRect> m_Menu3DItemRects;       // drawn items (OSD bitmap = video window client)
	std::vector<CRect>      m_Menu3DPanelRects;          // drawn boxes
	void DrawMenu3D();

	CCritSec		m_CBLock;

	UINT m_nDEFFLAGS;

	CRect          m_MainWndRectCashed;
	CString        m_strMessageCashed;
	OSD_MESSAGEPOS m_nMessagePosCashed = OSD_NOMESSAGE;
	CString        m_OSD_FontCashed;
	int            m_FontSizeCashed = 0;
	bool           m_bFontAACashed = false;

	// Seekbar
	__int64 m_llSeekStop = 0;
	__int64 m_llSeekPos  = 0;
	CRect   m_rectSeekBar;
	CRect   m_rectSlider;
	CRect   m_rectPosText;
	CRect   m_rectCursor;
	int     m_SeekbarTextHeight = 0;
	CFont   m_SeekbarFont;
	CComPtr<IDSMChapterBag> m_pChapterBag;

	int SliderCursorHeight = 0;
	int SliderCursorWidth  = 0;
	int SliderChapHeight   = 0;
	int SliderChapWidth    = 0;

public:
	COSD(CMainFrame* pMainFrame);
	~COSD();

	HRESULT Create(CWnd* pWnd);

	void Start(CWnd* pWnd, IMFVideoMixerBitmap* pMFVMB);
	void Start(CWnd* pWnd, IMadVRTextOsd* pMVTO);
	void Start(CWnd* pWnd);
	void Stop();

	void DisplayMessage(
		OSD_MESSAGEPOS nPos,
		LPCWSTR strMsg,
		int nDuration = 5000,
		const bool bPeriodicallyDisplayed = false,
		const int FontSize = 0,
		LPCWSTR OSD_Font = nullptr);
	void DebugMessage(LPCWSTR format, ...);
	void ClearMessage(bool hide = false);

	void SetMenu3D(const std::vector<OSDMenu3DPanel>& panels, CPoint pt);
	// true if pt (video window client coords) is over one of the boxes; level / idx: the line under it, idx -1 if none
	bool HitTestMenu3D(CPoint pt, int& level, int& idx);
	void ClearMenu3D();
	bool IsMenu3DVisible() const { return m_bMenu3DVisible; }

	void HideMessage(bool hide);
	void EnableShowMessage(bool bValue = true) { m_bShowMessage = bValue; };

	__int64 GetPos() const;
	__int64 GetRange() const;
	void SetPos(__int64 pos);
	void SetRange(__int64 stop);
	void SetPosAndRange(__int64 pos, __int64 stop);

	void OnSize(UINT nType, int cx, int cy);
	bool OnMouseMove(UINT nFlags, CPoint point);
	void OnMouseLeave();
	void RefreshMirrorBars(); // MPC-3D: redraw the main window's bars while they are shown
	bool OnLButtonDown(UINT nFlags, CPoint point);
	bool OnLButtonUp(UINT nFlags, CPoint point);

	void SetWndRect(const CRect& rc) { m_MainWndRect = rc; };

	OSD_TYPE GetOSDType() { return m_OSDType; };

	// MPC-3D: draw the OSD bitmap again and hand it to the renderer (picture split by the TV: the bars are drawn into it)
	bool IsOnShownMirrorBars(CPoint point); // MPC-3D: the point (window pixels) is on the bars drawn in the 3D picture
	void RedrawBitmapOSD() { if (m_OSDType == OSD_TYPE_BITMAP) { InvalidateBitmapOSD(); } }

	void SetChapterBag(CComPtr<IDSMChapterBag>& pCB);
	void RemoveChapters();

	void OverrideDPI(int dpix, int dpiy);
	bool UpdateButtonImages();

	DECLARE_DYNAMIC(COSD)

private:
	void UpdateBitmap();
	void CalcSeekbar();
	void CalcFlybar();
	void UpdateSeekBarPos(CPoint point);
	void DrawSeekbar();
	void DrawFlybar();
	void DrawRect(CRect& rect, CBrush* pBrush = nullptr, CPen* pPen = nullptr);
	void InvalidateBitmapOSD();
	void DrawMirrorWindows();
	// MPC-3D: NVIDIA frame packing: the main window's real bars, drawn in place of the seek bar (CMainFrame::GetFPMirrorBars)
	bool UpdateMirrorBarsRect();
	void DrawMirrorBars();
	HWND MirrorBarsTarget(CPoint point, CPoint& ptTarget) const;
	void SendMirrorBarsMouse(UINT msg, UINT nFlags, CPoint point);
	CRect m_rectMirrorBars;
	HWND  m_hMirrorBarsTarget = nullptr; // the bar control a click went to, until the button is released
	struct MirrorBarPicture { CRect rc; std::vector<DWORD> bits; };
	std::vector<MirrorBarPicture> m_MirrorBarPictures; // taken on the main thread only, drawn from any
	// MPC-3D: the time tooltip of the seek bar, drawn into the picture above the bar (a window would cover both eyes, or end the 3D)
	bool UpdateHoverTip(); // main thread only; true: it is not what is drawn now
	void RefreshHoverTip();
	void DrawHoverTip();
	CStringW  m_strHoverTip; // empty: no tooltip
	CPoint    m_ptHoverTip;  // the pointer's x and the top of the bar, window pixels
	ULONGLONG m_tHoverTip = 0;
	void DrawSoftSplit();
	void DrawSoftPointer(DWORD* pBits, int bw, int bh, CPoint pt);
	std::vector<DWORD> m_SoftPointer; // the arrow pointer: colour premultiplied, alpha = transparency (0 opaque)
	int m_iSoftPointerSize = 0;
	CPoint m_ptSoftPointerHot;
	void DrawMessage();
	void DrawDebug();

	void Reset();

	void DrawWnd();

	void GradientFill(CDC* pDc, CRect* rc);

	void CreateFontInternal();

	bool m_bPeriodicallyDisplayed = false;
	std::atomic_bool m_bTimerStarted = false;
	void StartTimer(const UINT nTimerDurarion);
	void EndTimer();

protected:
	BOOL PreCreateWindow(CREATESTRUCT& cs);
	BOOL PreTranslateMessage(MSG* pMsg);
	void OnPaint();
	BOOL OnEraseBkgnd(CDC* pDC);

	DECLARE_MESSAGE_MAP()

public:
	afx_msg void OnHide();
	afx_msg void OnDrawWnd();
};
