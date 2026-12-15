/*
 * (C) 2003-2006 Gabest
 * (C) 2006-2024 see Authors.txt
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
#include "SubPicImpl.h"

//
// CSubPicImpl
//

CSubPicImpl::CSubPicImpl()
	: CUnknown(L"CSubPicImpl", nullptr)
{
}

STDMETHODIMP CSubPicImpl::NonDelegatingQueryInterface(REFIID riid, void** ppv)
{
	return
		QI(ISubPic)
		__super::NonDelegatingQueryInterface(riid, ppv);
}

// ISubPic

STDMETHODIMP_(REFERENCE_TIME) CSubPicImpl::GetStart()
{
	return m_rtStart;
}

STDMETHODIMP_(REFERENCE_TIME) CSubPicImpl::GetStop()
{
	return m_rtStop;
}

STDMETHODIMP_(REFERENCE_TIME) CSubPicImpl::GetSegmentStart()
{
	return m_rtSegmentStart >= 0 ? m_rtSegmentStart : m_rtStart;
}

STDMETHODIMP_(REFERENCE_TIME) CSubPicImpl::GetSegmentStop()
{
	return m_rtSegmentStop >= 0 ? m_rtSegmentStop : m_rtStop;
}

STDMETHODIMP_(void) CSubPicImpl::SetSegmentStart(REFERENCE_TIME rtStart)
{
	m_rtSegmentStart = rtStart;
}

STDMETHODIMP_(void) CSubPicImpl::SetSegmentStop(REFERENCE_TIME rtStop)
{
	m_rtSegmentStop = rtStop;
}

STDMETHODIMP_(void) CSubPicImpl::SetStart(REFERENCE_TIME rtStart)
{
	m_rtStart = rtStart;
}

STDMETHODIMP_(void) CSubPicImpl::SetStop(REFERENCE_TIME rtStop)
{
	m_rtStop = rtStop;
}

STDMETHODIMP CSubPicImpl::CopyTo(ISubPic* pSubPic)
{
	CheckPointer(pSubPic, E_POINTER);

	pSubPic->SetStart(m_rtStart);
	pSubPic->SetStop(m_rtStop);
	pSubPic->SetSegmentStart(m_rtSegmentStart);
	pSubPic->SetSegmentStop(m_rtSegmentStop);
	pSubPic->SetDirtyRect(m_rcDirty);
	pSubPic->SetSize(m_size, m_vidrect);
	pSubPic->SetVirtualTextureSize(m_virtualTextureSize, m_virtualTextureTopLeft);
	pSubPic->SetInverseAlpha(m_bInvAlpha);
	pSubPic->SetStereoInk(m_stereoInk); // measured on the system memory copy, the renderer reads it from the one it draws

	return S_OK;
}

STDMETHODIMP CSubPicImpl::GetDirtyRect(RECT* pDirtyRect)
{
	return pDirtyRect ? *pDirtyRect = m_rcDirty, S_OK : E_POINTER;
}

STDMETHODIMP CSubPicImpl::GetSourceAndDest(
	RECT rcWindow, RECT rcVideo,
	RECT* pRcSource, RECT* pRcDest,
	BOOL bPositionRelative, CPoint ShiftPos,
	int xOffsetInPixels, const BOOL bUseSpecialCase) const
{
	if (m_rcDirty.IsRectEmpty()) {
		// for some reason needed for XySubFilter
		return E_ABORT;
	}

	CheckPointer(pRcSource, E_POINTER);
	CheckPointer(pRcDest, E_POINTER);

	if (m_size.cx > 0 && m_size.cy > 0) {
		double scaleX = 1.0, scaleY = 1.0;

		const CRect rcTarget = bPositionRelative || m_eSubtitleType != SUBTITLE_TYPE::ST_TEXT ? rcVideo : rcWindow;
		const CSize szTarget = rcTarget.Size();
		const bool bNeedSpecialCase = !!bUseSpecialCase && (m_eSubtitleType == SUBTITLE_TYPE::ST_HDMV || m_eSubtitleType == SUBTITLE_TYPE::ST_DVB || m_eSubtitleType == SUBTITLE_TYPE::ST_XYSUBPIC) && m_virtualTextureSize.cx > 720;
		bool bMatchesAR = true;
		if (bNeedSpecialCase) {
			const double subtitleAR	= double(m_virtualTextureSize.cx) / m_virtualTextureSize.cy;
			const double videoAR	= double(szTarget.cx) / szTarget.cy;

			const auto diffAR = std::abs(videoAR - subtitleAR);
			bMatchesAR = diffAR < 0.001;
			if (bMatchesAR || videoAR > subtitleAR) {
				scaleX = scaleY = double(szTarget.cx) / m_virtualTextureSize.cx;
			} else {
				scaleX = scaleY = double(szTarget.cy) / m_virtualTextureSize.cy;
			}
		} else {
			scaleX = double(szTarget.cx) / m_virtualTextureSize.cx;
			scaleY = double(szTarget.cy) / m_virtualTextureSize.cy;
		}
		CPoint offset = rcTarget.TopLeft();

		CRect rcTemp = m_rcDirty;
		*pRcSource = rcTemp;

		rcTemp.OffsetRect(m_virtualTextureTopLeft + CPoint(xOffsetInPixels, 0));
		rcTemp = CRect(lround(rcTemp.left   * scaleX),
					   lround(rcTemp.top    * scaleY),
					   lround(rcTemp.right  * scaleX),
					   lround(rcTemp.bottom * scaleY));
		rcTemp.OffsetRect(offset);

		if (bNeedSpecialCase && !bMatchesAR) {
			const auto extraHeight = szTarget.cy - m_virtualTextureSize.cy * scaleY;
			const auto extraWidth = szTarget.cx - m_virtualTextureSize.cx * scaleX;
			if (extraHeight != 0.0 || extraWidth != 0.0) {
				offset.SetPoint(lround(extraWidth / 2.), lround(extraHeight / 2.));
				rcTemp.OffsetRect(offset);
			}

			// shift bitmap subtitles if they go beyond the right/bottom border of the frame AND window
			offset.SetPoint(0, 0);
			const CSize szFixCrop(std::max(rcTarget.right, rcWindow.right), std::max(rcTarget.bottom, rcWindow.bottom));
			if (rcTemp.right > szFixCrop.cx) {
				offset.x -= (rcTemp.right - szFixCrop.cx);
			}
			if (rcTemp.bottom > szFixCrop.cy) {
				offset.y -= (rcTemp.bottom - szFixCrop.cy);
			}
			if (offset.x != 0 || offset.y != 0) {
				rcTemp.OffsetRect(offset);
			}
		}

		rcTemp.OffsetRect(ShiftPos);
		*pRcDest = rcTemp;

		return S_OK;
	}

	return E_INVALIDARG;
}

STDMETHODIMP CSubPicImpl::SetDirtyRect(RECT* pDirtyRect)
{
	return pDirtyRect ? m_rcDirty = *pDirtyRect, S_OK : E_POINTER;
}

STDMETHODIMP CSubPicImpl::GetMaxSize(SIZE* pMaxSize)
{
	return pMaxSize ? *pMaxSize = m_maxsize, S_OK : E_POINTER;
}

STDMETHODIMP CSubPicImpl::SetSize(SIZE size, RECT vidrect)
{
	m_size = size;
	m_vidrect = vidrect;

	if (m_size.cx > m_maxsize.cx) {
		m_size.cy = MulDiv(m_size.cy, m_maxsize.cx, m_size.cx);
		m_size.cx = m_maxsize.cx;
	}

	if (m_size.cy > m_maxsize.cy) {
		m_size.cx = MulDiv(m_size.cx, m_maxsize.cy, m_size.cy);
		m_size.cy = m_maxsize.cy;
	}

	if (m_size.cx != size.cx || m_size.cy != size.cy) {
		m_vidrect.top    = MulDiv(m_vidrect.top,    m_size.cx, size.cx);
		m_vidrect.bottom = MulDiv(m_vidrect.bottom, m_size.cx, size.cx);
		m_vidrect.left   = MulDiv(m_vidrect.left,   m_size.cy, size.cy);
		m_vidrect.right  = MulDiv(m_vidrect.right,  m_size.cy, size.cy);
	}
	m_virtualTextureSize = m_size;

	return S_OK;
}

STDMETHODIMP CSubPicImpl::GetSize(SIZE* pSize)
{
	return pSize ? *pSize = m_size, S_OK : E_POINTER;
}


STDMETHODIMP CSubPicImpl::SetVirtualTextureSize (const SIZE pSize, const POINT pTopLeft)
{
	m_virtualTextureSize.SetSize(pSize.cx, pSize.cy);
	m_virtualTextureTopLeft.SetPoint(pTopLeft.x, pTopLeft.y);

	return S_OK;
}

// One pass over the rendered area of a system memory subtitle picture, on the subtitle thread (a GPU readback is not needed).
// Per row only the first and last ink pixel of each side of the centre are looked for, as only bounding boxes are wanted.
// The centre lines are those of the virtual texture: the frame the subtitle is authored for, which is the video frame.
STDMETHODIMP_(void) CSubPicImpl::AnalyzeStereoInk(const SubPicDesc& spd, const RECT& rcRendered, bool bAnalyze)
{
	m_stereoInk = SubPicStereoInk();

	if (!bAnalyze || !g_bSubPicStereoInk || !spd.bits || spd.bpp != 32 || spd.pitch <= 0) {
		return;
	}

	const bool bVirtual = m_virtualTextureSize.cx > 0 && m_virtualTextureSize.cy > 0;
	const CSize canvas = bVirtual ? m_virtualTextureSize : CSize(spd.w, spd.h);
	const CPoint tl = bVirtual ? m_virtualTextureTopLeft : CPoint(0, 0);
	if (canvas.cx < 2 || canvas.cy < 2) {
		return;
	}

	CRect rc;
	if (!rc.IntersectRect(CRect(rcRendered), CRect(0, 0, spd.w, spd.h)) || rc.IsRectEmpty()) {
		return;
	}

	// centre lines and the +-2% strips around them, in texture coordinates
	const int xm = canvas.cx / 2 - tl.x;
	const int ym = canvas.cy / 2 - tl.y;
	const int sx = std::max<int>(1, canvas.cx * 2 / 100);
	const int sy = std::max<int>(1, canvas.cy * 2 / 100);
	const int xs = std::clamp(xm, (int)rc.left, (int)rc.right);

	// a normal alpha channel is 0 for nothing; with the inverse alpha the surface is cleared to opaque and 255 is nothing
	const bool bInv = m_bInvAlpha;
	auto isInk = [bInv](const BYTE* p) {
		return bInv ? p[3] > 32 : p[3] < 223;
	};
	auto span = [&isInk](const BYTE* row, int x0, int x1, int& first, int& last) {
		if (x0 >= x1) {
			return false;
		}
		int a = x0;
		while (a < x1 && !isInk(row + a * 4)) {
			a++;
		}
		if (a == x1) {
			return false;
		}
		int b = x1 - 1;
		while (b > a && !isInk(row + b * 4)) {
			b--;
		}
		first = a;
		last = b;
		return true;
	};
	auto grow = [](CRect& r, int l, int t, int rt, int b) {
		if (r.IsRectNull()) {
			r.SetRect(l, t, rt + 1, b + 1);
		} else {
			r.left = std::min<LONG>(r.left, l);
			r.top = std::min<LONG>(r.top, t);
			r.right = std::max<LONG>(r.right, rt + 1);
			r.bottom = std::max<LONG>(r.bottom, b + 1);
		}
	};

	SubPicStereoInk ink;
	ink.canvas = canvas;
	for (int y = rc.top; y < rc.bottom; y++) {
		const BYTE* row = spd.bits + (size_t)y * spd.pitch;
		int f[2] = {}, l[2] = {};
		const bool in[2] = { span(row, rc.left, xs, f[0], l[0]), span(row, xs, rc.right, f[1], l[1]) };
		if (!in[0] && !in[1]) {
			continue;
		}

		const int yc = y + tl.y; // canvas coordinates from here on
		for (int i = 0; i < 2; i++) {
			if (in[i]) {
				grow(ink.sbs[i], f[i] + tl.x, yc, l[i] + tl.x, yc);
			}
		}
		if (!ink.bSbsCentre) {
			int a, b;
			ink.bSbsCentre = span(row, std::max<int>(rc.left, xm - sx), std::min<int>(rc.right, xm + sx), a, b);
		}

		const int first = in[0] ? f[0] : f[1];
		const int last = in[1] ? l[1] : l[0];
		grow(ink.tb[y < ym ? 0 : 1], first + tl.x, yc, last + tl.x, yc);
		if (yc >= canvas.cy / 2 - sy && yc < canvas.cy / 2 + sy) {
			ink.bTbCentre = true;
		}
	}

	ink.bValid = true;
	m_stereoInk = ink;
}

STDMETHODIMP CSubPicImpl::SetType(SUBTITLE_TYPE subtitleType)
{
	m_eSubtitleType = subtitleType;

	return S_OK;
}

STDMETHODIMP CSubPicImpl::GetType(SUBTITLE_TYPE* pSubtitleType)
{
	CheckPointer(pSubtitleType, E_POINTER);

	*pSubtitleType = m_eSubtitleType;

	return S_OK;
}

STDMETHODIMP_(void) CSubPicImpl::SetInverseAlpha(bool bInverted)
{
	m_bInvAlpha = bInverted;
}

//
// ISubPicAllocatorImpl
//

CSubPicAllocatorImpl::CSubPicAllocatorImpl(SIZE cursize, bool fDynamicWriteOnly)
	: CUnknown(L"ISubPicAllocatorImpl", nullptr)
	, m_cursize(cursize)
	, m_curvidrect(CPoint(0, 0), m_cursize)
	, m_fDynamicWriteOnly(fDynamicWriteOnly)
{
}

STDMETHODIMP CSubPicAllocatorImpl::NonDelegatingQueryInterface(REFIID riid, void** ppv)
{
	return
		QI(ISubPicAllocator)
		__super::NonDelegatingQueryInterface(riid, ppv);
}

// ISubPicAllocator

STDMETHODIMP CSubPicAllocatorImpl::SetCurSize(SIZE cursize)
{
	m_cursize = cursize;
	return S_OK;
}

STDMETHODIMP CSubPicAllocatorImpl::SetCurVidRect(RECT curvidrect)
{
	m_curvidrect = curvidrect;
	return S_OK;
}

STDMETHODIMP CSubPicAllocatorImpl::GetStatic(ISubPic** ppSubPic)
{
	CheckPointer(ppSubPic, E_POINTER);

	{
		CAutoLock cAutoLock(&m_staticLock);

		CSize size(0, 0);
		if (m_pStatic && (FAILED(m_pStatic->GetSize(&size)) || size.cx != m_cursize.cx) || (size.cy != m_cursize.cy)) {
			m_pStatic.Release();
		}

		if (!m_pStatic) {
			if (!Alloc(true, &m_pStatic) || !m_pStatic) {
				return E_OUTOFMEMORY;
			}
		}

		*ppSubPic = m_pStatic;
	}

	(*ppSubPic)->AddRef();
	(*ppSubPic)->SetSize(m_cursize, m_curvidrect);

	return S_OK;
}

STDMETHODIMP CSubPicAllocatorImpl::AllocDynamic(ISubPic** ppSubPic)
{
	CheckPointer(ppSubPic, E_POINTER);

	if (!Alloc(false, ppSubPic) || !*ppSubPic) {
		return E_OUTOFMEMORY;
	}

	(*ppSubPic)->SetSize(m_cursize, m_curvidrect);

	return S_OK;
}

STDMETHODIMP_(bool) CSubPicAllocatorImpl::IsDynamicWriteOnly()
{
	return m_fDynamicWriteOnly;
}

STDMETHODIMP CSubPicAllocatorImpl::ChangeDevice(IUnknown* pDev)
{
	return Reset();
}

STDMETHODIMP CSubPicAllocatorImpl::Reset()
{
	CAutoLock cAutoLock(&m_staticLock);

	m_pStatic.Release();
	return S_OK;
}

STDMETHODIMP_(void) CSubPicAllocatorImpl::SetInverseAlpha(bool bInverted)
{
	m_bInvAlpha = bInverted;
}
