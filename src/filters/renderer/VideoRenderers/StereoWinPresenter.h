/*
 * MPC-3D: Windows (DXGI 1.2) stereo presenter, see StereoWinPresenter.cpp
 */

#pragma once

#include <memory>

// Shows the two finished eye images of the D3D9Ex renderer (STEREO3D_TopBottom_to_WinStereo) through a D3D11 flip-model
// swap chain with Stereo = TRUE. Why: AMD and Intel drivers offer DXGI stereo display modes; with such a mode the driver sends
// the HDMI 1.4a 3D signalling by itself and the TV switches to frame packed 3D. (NVIDIA's driver offers none.)
//
// Threads: the windows and the swap chain are created, resized, made fullscreen and destroyed on the UI thread only (DXGI sends
// window messages while doing so). The renderer thread just states what it wants with SetTarget() (which posts a message to the
// UI thread when the wish changed) and calls Present() every frame, which never waits for the UI thread (it skips the frame
// when the UI thread is busy changing the state).
class CWinStereoPresenter
{
public:
	struct Params {
		HWND   hWndVideo   = nullptr; // the renderer's window (the swap chain window is its child, or a popup over the monitor in fullscreen)
		LUID   luid        = {};      // adapter of the renderer's D3D9Ex device: the D3D11 device is created on the same one
		RECT   rcWindow    = {};      // the renderer's window rect (client coordinates of hWndVideo)
		bool   bFullscreen = false;   // the player's fullscreen window covers the monitor: use a stereo display mode
		bool   bPlayerFullscreen = false; // the player is in its fullscreen state, whatever size its window has at the moment
		double fps         = 0.0;     // frame rate of the video (0: unknown), picks the display mode
	};

	CWinStereoPresenter();
	~CWinStereoPresenter();

	// Registers the window class and creates the (hidden) windows. They must belong to the main thread of the player (the graph
	// thread blocks while a file is opened, which would freeze the fullscreen window): called from another thread, the creation is
	// posted to the main window and happens a moment later (Present() skips frames until then). False: stereo can not be used.
	bool Create(HWND hWndVideo);
	// Leaves fullscreen and releases everything (from another thread it asks the UI thread, with a timeout).
	void Destroy();
	// asked for with Create() (the windows may still be coming) and the D3D11 side did not fail for good
	bool IsUsable() const;
	// the swap chain is in DXGI exclusive fullscreen on a stereo display mode right now
	bool IsFullscreen() const;

	// lip sync: how much earlier than its time a frame has to be drawn, and when the frame painted next should be on the screen
	// (100 ns, the clock of GetPerfCounter())
	LONGLONG GetAdvance() const;
	void SetFrameDue(LONGLONG llDue);

	// Disc menus: the next section of a disc gets a new renderer. With KeepOnDestroy(true) the next Destroy() of a presenter in stereo
	// fullscreen parks its screen (last picture, display mode) instead of closing it, and the next Create() for the same window takes it
	// over: the TV sees no change. ReleaseKept() (UI thread) closes a parked screen nobody took.
	static void KeepOnDestroy(bool bKeep);
	static void ReleaseKept();

	// the window that shows the stereo fullscreen right now (also while it is kept between two renderers), or null. It covers the
	// player's own window and must keep the focus.
	static HWND GetScreenWindow();
	// the player's fullscreen state, set by the player's frame window whenever it changes
	static void SetPlayerFullscreen(bool bFullscreen);
	static bool IsPlayerFullscreen();
	// the user wants exclusive instead of borderless fullscreen (counts from the next fullscreen on)
	static void SetExclusive(bool bExclusive);
	static bool IsExclusive();
	// the player is in fullscreen, but 3D waits (the user is asked something first)
	static void SetHold(bool bHold);
	// borderless 3D: tells whether a window was on this monitor before its display mode changed (called on the UI thread)
	static void SetWasOnMonitor(bool (*pfn)(HWND hWnd, LPCWSTR monitor));
	static bool IsHeld();

	// Logging builds: where the time of a frame goes, one log line a second. Milliseconds, except PerfQueue (frames decoded and waiting).
	enum PerfItem { PerfLate, PerfQueue, PerfDraw, PerfVBlank, PerfGpu9, PerfCopy, PerfPresent, PerfDropped, PerfMerged, PerfShown, PerfError, PerfItems };
#if defined(_DEBUG_LOGFILE)
	static void Perf(PerfItem item, double value);
#else
	static void Perf(PerfItem, double) {}
#endif

	// player start: switches Windows' 3D display mode off if a player that switched it on died without doing so
	static void RecoverStereoSetting();

	// the renderer made new shared textures (its device was reset): the presenter must reopen them before the next copy
	void InvalidateTextures();

	// any thread, cheap: what the presenter should look like
	void SetTarget(const Params& params);
	// size of the eye images to render now (the swap chain buffer: the stereo display mode in fullscreen, else the window). 0 x 0: not ready.
	SIZE GetTargetSize() const;
	// renderer thread: shows the two shared D3D9Ex textures (left, right eye). S_FALSE: nothing shown (not ready, UI thread busy).
	HRESULT Present(HANDLE hLeft, HANDLE hRight, bool bVSync);

private:
	struct Impl;
	static std::shared_ptr<Impl>& Kept();
	std::shared_ptr<Impl> m_p;
};
