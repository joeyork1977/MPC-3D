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

#pragma once

// Full-frame graphics drawn over the video (Blu-ray menus). The image covers the whole video frame of one eye
// (normally 1920x1080), pixels are premultiplied ARGB (A in the high byte, D3DFMT_A8R8G8B8 layout).
interface __declspec(uuid("4C2F6B0E-8D61-4E8B-9A3B-2C7E1F5D9A10"))
IMPC3DOverlay :
public IUnknown {
	// pARGB == nullptr clears the overlay. The data is copied.
	STDMETHOD(SetOverlayARGB)(const DWORD* pARGB, int width, int height) PURE;
};
