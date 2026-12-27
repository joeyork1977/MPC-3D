/*
 * (C) 2003-2006 Gabest
 * (C) 2006-2022 see Authors.txt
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
#include "IAllocatorPresenter.h"

HRESULT CreateAllocatorPresenter(const CLSID& clsid, HWND hWnd, bool bFullscreen, IAllocatorPresenter** ppAP);

// Frame packed 3D (NVIDIA 3D Vision): one plain D3D9 fullscreen device for a whole Blu-ray with disc menus.
// Every section of a disc is a new graph with a new renderer. A new device each time makes the display mode and the
// stereo driver start over, which fails at random. NV3DKeepDeviceOnRelease(true) before closing the graph makes the
// renderer that is released next hand its device (and focus window) over; the next renderer with the same window
// takes it. NV3DReleaseKeptDevice() frees a device nobody took.
void NV3DKeepDeviceOnRelease(bool bKeep);
void NV3DReleaseKeptDevice();
// What the NVIDIA driver says about 3D on the fullscreen device: 0 not known yet, 1 on, 2 still off after 5 s of frames
int NV3DGetState();

CString GetWindowsErrorMessage(HRESULT _Error, HMODULE _Module);
const wchar_t* D3DFormatToString(D3DFORMAT format);
const wchar_t* GetD3DFormatStr(D3DFORMAT Format);

HRESULT LoadSurfaceFromMemory(IDirect3DSurface9* pDestSurface, LPCVOID pSrcMemory, UINT SrcPitch, UINT SrcHeight);

// Notify playback events
interface __declspec(uuid("7DB66F45-A3CB-4B06-8219-916C33E53E2D"))
IPlaybackNotify :
public IUnknown {
	STDMETHOD(Stop)() PURE;
};
