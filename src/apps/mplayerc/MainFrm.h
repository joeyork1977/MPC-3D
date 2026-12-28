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

#pragma once

#include "Misc.h"
#include "PlayerChildView.h"
#include "PlayerPreView.h"
#include "PlayerFlyBar.h"
#include "PlayerSeekBar.h"
#include "PlayerToolBar.h"
#include "PlayerInfoBar.h"
#include "PlayerStatusBar.h"
#include "PlayerSubresyncBar.h"
#include "PlayerPlaylistBar.h"
#include "PlayerCaptureBar.h"
#include "PlayerNavigationBar.h"
#include "PlayerShaderEditorBar.h"
#include "PPageSheet.h"
#include "PPageFileInfoSheet.h"
#include "OpenMediaData.h"
#include "FileDropTarget.h"
#include "KeyProvider.h"
#include "PlayerYtDlp.h"
#include "SvgHelper.h"
#include "HistoryDlg.h"

#include "mplayerc.h"
#include "HistoryFile.h"

#include "DSUtil/DSMPropertyBag.h"
#include "DSUtil/FontInstaller.h"
#include "DSUtil/SimpleBuffer.h"
#include "SubPic/ISubPic.h"

#include "BaseGraph.h"
#include "ShockwaveGraph.h"

#include <IChapterInfo.h>
#include <IKeyFrameInfo.h>
#include <IBufferInfo.h>
#include <ID3DFullscreenControl.h>
#include <HighDPI.h>

#include "WebServer.h"
#include <d3d9.h>
#include <vmr9.h>
#include <evr.h>
#include <evr9.h>
#include <Il21dec.h>
#include "OSD.h"
#include "LcdSupport.h"
#include "MpcApi.h"
#include "filters/renderer/SyncClock/SyncClock.h"
#include "filters/transform/DecSSFilter/IfoFile.h"
#include "IDirectVobSub.h"
#include <ExtLib/ui/sizecbar/scbarg.h>
#include <afxinet.h>
#include "ColorControl.h"
#include "RateControl.h"
#include "DiskImage.h"
#include "BDNavigator.h"
#include <filters/renderer/VideoRenderers/AllocatorCommon.h>
#include "MediaControls.h"
#include "WindowPositionKeeper.h"
#include <limits>
#include <atomic>

#define USE_MEDIAINFO_STATIC
#include <MediaInfo/MediaInfo.h>

#include <filesystem>

class CFullscreenWnd;
struct ID3DFullscreenControl;
struct TunerScanData;
class CComPropertySheet;

enum PMODE {
	PM_NONE,
	PM_FILE,
	PM_DVD,
	PM_CAPTURE
};

interface __declspec(uuid("6E8D4A21-310C-11d0-B79A-00AA003767A7")) // IID_IAMLine21Decoder
IAMLine21Decoder_2 :
public IAMLine21Decoder {};

/*
class CKeyFrameFinderThread : public CWinThread, public CCritSec
{
	DECLARE_DYNCREATE(CKeyFrameFinderThread);

public:
	CKeyFrameFinderThread() {}

	CUIntArray m_kfs; // protected by (CCritSec*)this

	BOOL InitInstance();
	int ExitInstance();

	DECLARE_MESSAGE_MAP()
	afx_msg void OnExit(WPARAM wParam, LPARAM lParam);
	afx_msg void OnIndex(WPARAM wParam, LPARAM lParam);
	afx_msg void OnBreak(WPARAM wParam, LPARAM lParam);
};
*/

interface ISubClock;

class CMainFrame : public CFrameWnd, public CDropTarget, public CDPI
{
	friend class CPPageFileInfoSheet;
	friend class CPPageLogo;
	friend class CChildView;
	friend class CThumbsTaskDlg;
	friend class CShaderEditorDlg;
	friend class CTextPassThruFilter;
	friend class CWebClientSocket;
	friend class CGraphThread;
	friend class CPPageSubtitles;
	friend class CPPageSoundProcessing;
	friend class CPPageInterface;
	friend class CMPlayerCApp;
	friend class CPlayerPlaylistBar;
	friend class CPPageSync;
	friend class CPPageVideo;
	friend class CMediaControls;

	// TODO: wrap these graph objects into a class to make it look cleaner

	CComPtr<IGraphBuilder2>         m_pGB;
	CComQIPtr<IMediaControl>        m_pMC;
	CComQIPtr<IMediaEventEx>        m_pME;

	CComQIPtr<IVideoWindow>         m_pVW;
	CComQIPtr<IBasicVideo>          m_pBV;
	CComQIPtr<IBasicAudio>          m_pBA;
	CComQIPtr<IMediaSeeking>        m_pMS;
	CComQIPtr<IVideoFrameStep>      m_pFS;
	CComQIPtr<IQualProp, &IID_IQualProp> m_pQP;
	CComQIPtr<IAMOpenProgress>      m_pAMOP;

	CComQIPtr<IDvdControl2>         m_pDVDC;
	CComQIPtr<IDvdInfo2>            m_pDVDI;

	// SmarkSeek
	CComPtr<IGraphBuilder2>         m_pGB_preview;
	CComQIPtr<IMediaControl>        m_pMC_preview;
	CComQIPtr<IMediaSeeking>        m_pMS_preview;
	CComQIPtr<IVideoWindow>         m_pVW_preview;
	CComQIPtr<IBasicVideo>          m_pBV_preview;
	CComQIPtr<IDvdControl2>         m_pDVDC_preview;
	CComQIPtr<IDvdInfo2>            m_pDVDI_preview; // VtX: usually not necessary but may sometimes be necessary.
	CComPtr<IMFVideoDisplayControl> m_pMFVDC_preview;
	CComPtr<IAllocatorPresenter>    m_pCAP_preview;
	//

	CComPtr<ICaptureGraphBuilder2>  m_pCGB;
	CStringW                        m_VidDispName, m_AudDispName;
	CComPtr<IBaseFilter>            m_pVidCap, m_pAudCap;
	CComPtr<IAMStreamConfig>        m_pAMVSCCap, m_pAMVSCPrev, m_pAMASC;
	CComPtr<IAMCrossbar>            m_pAMXBar;
	CComPtr<IAMTVTuner>             m_pAMTuner;
	CComPtr<IAMDroppedFrames>       m_pAMDF;

	CComPtr<IVMRMixerControl9>      m_pVMRMC9;
	CComPtr<IMFVideoDisplayControl> m_pMFVDC;
	CComPtr<IMFVideoProcessor>      m_pMFVP;
	CComPtr<IMFVideoMixerBitmap>    m_pMFVMB;

	CComPtr<IAMLine21Decoder_2>     m_pLN21;
	CComPtr<IVMRWindowlessControl9> m_pVMRWC;

	CComPtr<ID3DFullscreenControl>	m_pD3DFS;

	CComPtr<IPlaybackNotify>		m_pPlaybackNotify;

	CComPtr<IMadVRTextOsd>			m_pMVTO;

	CComPtr<IAllocatorPresenter>	m_pCAP;
	CLSID m_clsidCAP = GUID_NULL;

	CComPtr<IMadVRSubclassReplacement> m_pMVRSR;
	CComPtr<IMadVRSettings> m_pMVRS;
	CComPtr<IMadVRCommand> m_pMVRC;
	CComPtr<IMadVRInfo> m_pMVRI;
	CComPtr<IMadVRFrameGrabber> m_pMVRFG;

	CComQIPtr<IBaseFilter>			m_pMainSourceFilter;
	CComQIPtr<IBaseFilter>			m_pSwitcherFilter;
	CComQIPtr<IFileSourceFilter>	m_pMainFSF;
	CComQIPtr<IKeyFrameInfo>		m_pKFI;
	CComQIPtr<IAMMediaContent, &IID_IAMMediaContent> m_pAMMC[2];

	CComQIPtr<IDirectVobSub>		m_pDVS;

	bool							m_bMainIsMPEGSplitter;

	// external fonts

	CFontInstaller m_FontInstaller;

	// subtitles

	CCritSec m_csSubLock;
	std::list<CComPtr<ISubStream>> m_pSubStreams;
	std::list<ISubStream*> m_ExternalSubstreams;
	int m_iSubtitleSel; // if (m_iSubtitleSel & 0x80000000) - disabled
	CComPtr<ISubStream> m_pCurrentSubStream;

	// windowing
	int m_iVideoSize;
	CRect m_lastWindowRect;
	CPoint m_lastMouseMove, m_lastMouseMoveFullScreen;

	CRect m_rcDesktop;

	void ShowControls(int nCS, bool fSave = true);
	void CalcControlsSize(CSize& cSize);

	bool m_bDelaySetOutputRect = false;
	void SetDefaultWindowRect(int iMonitor, const bool bLastCall);
	void SetDefaultFullscreenState();
	void RestoreDefaultWindowRect();
	void ZoomVideoWindow(bool snap = true, double scale = -1);
	double GetZoomAutoFitScale();
	CRect GetInvisibleBorderSize() const;
	void ClampWindowRect(RECT& windowRect);

	void SetAlwaysOnTop(int i);

	COLORREF m_colMenuBk;
	HBRUSH m_hMainMenuBrush = nullptr;
	HBRUSH m_hPopupMenuBrush = nullptr;

	COLORREF m_colTitleBk = {};
	const COLORREF m_colTitleBkSystem = 0xFFFFFFFF;

	CMenu m_popupMainMenu;
	CMenu m_popupMenu;
	CMenu m_openCDsMenu;
	CMenu m_recentfilesMenu;
	CMenu m_languageMenu;
	CMenu m_filtersMenu;
	CMenu m_shadersMenu;
	CMenu m_AudioMenu;
	CMenu m_SubtitlesMenu;
	CMenu m_VideoStreamsMenu;
	CMenu m_chaptersMenu;
	CMenu m_favoritesMenu;
	CMenu m_RButtonMenu;
	CMenu m_VideoFrameMenu;
	CMenu m_PanScanMenu;
	CMenu m_ShadersMenu;
	CMenu m_AfterPlaybackMenu;
	CMenu m_NavigateMenu;

	// dynamic menus
	void MakeEmptySubMenu(CMenu& menu);
	void SetupOpenCDSubMenu();
	void SetupFiltersSubMenu();
	void SetupAudioSubMenu();
	void SetupAudioRButtonMenu();
	void SetupSubtitlesSubMenu();
	void SetupSubtitlesRButtonMenu();
	void SetupAudioTracksSubMenu();
	void SetupSubtitleTracksSubMenu();
	void SetupVideoStreamsSubMenu();
	void SetupNavChaptersSubMenu();
	void SetupFavoritesSubMenu();
	void SetupRecentFilesSubMenu();
	void SetupLanguageMenu();

	IBaseFilter* FindSwitcherFilter();
	void SetupAMStreamSubMenu(CMenu& submenu, UINT id, DWORD dwSelGroup);
	void SelectAMStream(UINT id, DWORD dwSelGroup);

	#define SUBTITLE_GROUP 2
	void SetupSubtilesAMStreamSubMenu(CMenu& submenu, UINT id);
	void SelectSubtilesAMStream(UINT id);

	std::vector<CComQIPtr<IUnknown, &IID_IUnknown>> m_pparray;
	std::vector<CComQIPtr<IAMStreamSelect>> m_ssarray;

	struct Stream {
		int  Filter = 0;
		int  Index  = 0;
		int  Num    = -1;
		int  Sel    = -1;
		bool Ext    = false;
		bool forced = false;
		bool def    = false;
		CString Name;
	};

	BOOL SelectMatchTrack(const std::vector<Stream>& Tracks, CString pattern, const BOOL bExtPrior, size_t& nIdx, bool bAddForcedAndDefault = true);

	std::vector<Stream> m_SubtitlesStreams;
	void SubFlags(CString strname, bool& forced, bool& def);
	size_t GetSubSelIdx();
	int m_nInternalSubsCount;
	int m_nSelSub2;

	static constexpr size_t NO_SUBTITLES_INDEX = std::numeric_limits<UINT>::max();

	// chapters (file mode)
	CComPtr<IDSMChapterBag> m_pCB;
	ULONG m_chapterTitleNum = 0;
	void SetupChapters();

	//

	void AddTextPassThruFilter();

	int m_nLoops;
	REFERENCE_TIME m_abRepeatPositionA, m_abRepeatPositionB, m_fileEndPosition;
	bool m_abRepeatPositionAEnabled, m_abRepeatPositionBEnabled;

	bool m_bCustomGraph;
	bool m_bShockwaveGraph;

	CComPtr<ISubClock> m_pSubClock;

	bool m_bFrameSteppingActive;
	int m_nStepForwardCount;
	REFERENCE_TIME m_rtStepForwardStart;
	int m_nVolumeBeforeFrameStepping;

	bool m_bEndOfStream;
	bool m_bGraphEventComplete;

	bool m_bBuffering;

	bool m_bLiveWM;

	void SendStatusMessage(const CString& msg, const int nTimeOut);
	void SendStatusCompactPath(const CString& path);

	CString m_playingmsg, m_closingmsg;

	REFERENCE_TIME m_rtDurationOverride;

	CComPtr<IUnknown> m_pProv;

	void CleanGraph();

	void ShowOptions(int idPage = 0);

	HRESULT GetDisplayedImage(CSimpleBlock<BYTE>& dib, CString& errmsg);
	HRESULT GetCurrentFrame(CSimpleBlock<BYTE>& dib, CString& errmsg);
	HRESULT GetOriginalFrame(CSimpleBlock<BYTE>& dib, CString& errmsg);
	HRESULT RenderCurrentSubtitles(BYTE* pData);
	bool SaveDIB(LPCWSTR fn, BYTE* pData, long size);
	bool IsRendererCompatibleWithSaveImage();
	void SaveImage(LPCWSTR fn, bool displayed);
	void SaveThumbnails(LPCWSTR fn);
	//

	std::unique_ptr<CWebServer> m_pWebServer;
	PMODE m_ePlaybackMode;
	ULONG m_lCurrentChapter;
	ULONG m_lChapterStartTime;

	bool m_bWasPausedOnMinimizedVideo = false;

	bool m_bBeginCapture = false;
	CPoint m_beginCapturePoint;

public:
	enum {
		TIMER_STREAMPOSPOLLER = 1,
		TIMER_STREAMPOSPOLLER2,
		TIMER_FULLSCREENCONTROLBARHIDER,
		TIMER_MOUSEHIDER,
		TIMER_STATS,
		TIMER_STATUSERASER,
		TIMER_FLYBARWINDOWHIDER,
		TIMER_DM_AUTOCHANGING,
		TIMER_PAUSE,
		TIMER_MOUSE_LEFT_LONGPRESS_SPEED,
		TIMER_BDNAV_RESUME,          // disc menus in frame packed 3D: start playing once the TV has locked on to 3D
		TIMER_WINSTEREO_WINDOW,      // Windows stereo: the player's own window back where it was once the desktop mode has settled
		TIMER_WINPOS_RESTORE,        // frame packed 3D: put the other applications' windows back once the desktop mode has settled
		TIMER_WINSTEREO_MONITOR,     // Windows stereo: the window moved to another monitor, repaint so the renderer checks its adapter
		TIMER_WINSTEREO_CONTROLS,    // Windows stereo fullscreen: refreshes the bars drawn in the picture, notices when the 3D screen is gone
		TIMER_WINSTEREO_UNLOCK,      // Windows stereo: Windows was unlocked, 3D fullscreen again and play
		TIMER_WINSTEREO_LINK,        // Windows stereo: the monitor of the 3D screen went or came (AV receiver, TV): once it is back and quiet, rewind and play
		TIMER_README_FRONT,          // the browser with the help comes in front of the player
		TIMER_CURSOR_KEEPER,         // the mouse pointer stays on its display while the display mode changes
		TIMER_AMDSCREEN_ASK,         // Windows stereo: a 3D file was opened in fullscreen, ask borderless or exclusive before it plays
		TIMER_WINSTEREO_REPAINT,     // Windows stereo: the renderer's screen is new or resized (empty), show a paused picture in it
		TIMER_PAUSED_REFRESH,        // a paused video lost its picture to a renderer device reset: show it again once the resets have stopped
		TIMER_NV3D_PAUSED_PAINT,     // NVIDIA frame packed fullscreen: keep presenting a paused frame so 3D Vision switches the TV to 3D
		TIMER_NV3D_RECOVER,          // NVIDIA frame packed fullscreen: the TV dropped the 1080p 3D mode (an AV receiver or the TV switched on or off): set 3D up again
		TIMER_FRAME_CHECK,           // after a change of the scaling or the display mode: do the title bar and the menu have the right size
		TIMER_FSSPLIT                // fullscreen picture split by the TV: moves the pointer drawn per eye, refreshes the per-eye bars
	};

	void SetColorMenu();
	void SetColorMenu(CMenu& menu);

	void SetColorTitle(const bool bSystemOnly = false);

	void StartWebServer(int nPort);
	void StopWebServer();

	PMODE GetPlaybackMode() const {
		return m_ePlaybackMode;
	}
	void SetPlaybackMode(PMODE eNewStatus);
	bool IsMuted() {
		return m_wndToolBar.GetVolume() == -10000;
	}
	int GetVolume() {
		return m_wndToolBar.m_volctrl.GetPos();
	}
	void SetBalance(int balance);

	HWND m_hWnd_toolbar;

public:
	CMainFrame();
	DECLARE_DYNAMIC(CMainFrame)

	// Attributes
public:
	bool m_bFullScreen;
	bool m_bFullScreenChangingMode;
	bool m_bFirstFSAfterLaunchOnFullScreen;
	bool m_bStartInD3DFullscreen;
	bool m_bLaunchFSAfterLoad = false; // NVIDIA 3D started with /fullscreen: entered when the file is loaded, like by hand
	bool m_bHideCursor;

	CComPtr<IBaseFilter> m_pRefClock; // Adjustable reference clock. GothSync
	CComPtr<ISyncClock> m_pSyncClock;

	bool IsFrameLessWindow() const {
		return(m_bFullScreen || AfxGetAppSettings().iCaptionMenuMode == MODE_BORDERLESS);
	}
	bool IsCaptionHidden() const {//If no caption, there is no menu bar. But if is no menu bar, then the caption can be.
		return(!m_bFullScreen && AfxGetAppSettings().iCaptionMenuMode > MODE_HIDEMENU);//!=MODE_SHOWCAPTIONMENU && !=MODE_HIDEMENU
	}
	bool IsMainMenuVisible() const {
		return GetMenuBarVisibility() == AFX_MBV_KEEPVISIBLE;
	}
	bool IsSomethingLoaded() const {
		return((m_eMediaLoadState == MLS_LOADING || m_eMediaLoadState == MLS_LOADED) && !IsD3DFullScreenMode());
	}
	bool IsPlaylistEmpty() {
		return(m_wndPlaylistBar.GetCount() == 0);
	}
	bool IsInteractiveVideo() const {
		return(m_bShockwaveGraph);
	}

	bool IsD3DFullScreenMode() const;
	bool CursorOnD3DFullScreenWindow() const;
	bool CanShowDialog() const;
	void DestroyD3DWindow();

	CControlBar* m_pLastBar;

	static bool GetCurDispMode(dispmode& dm, const CString& DisplayName);
	static bool GetDispMode(const DWORD iModeNum, dispmode& dm, const CString& DisplayName);

	void UpdateWindowTitle();

private:
	void SetDispMode(const dispmode& dm, const CString& DisplayName, const BOOL bForceRegistryMode = FALSE, const BOOL bIgnoreEnabled = FALSE);

	// Stereo 3D "Frame packed (NVIDIA 3D Vision)": forced 1920x1080 @ 23/24 Hz display mode
	bool IsFramePackedNV() const;
	void NV3DCheckForeground();
	bool m_bNV3DSessionLocked = false; // Windows is locked, with a video open in the NVIDIA mode
	bool m_bNV3DSessionPlay = false;   // unlocked again: play once 3D is back
	bool m_bNV3DEnteredPaused = false; // NVIDIA 3D fullscreen was entered with the video paused; until it plays again
	CString m_strNV3DOSD;             // the display mode message of the NVIDIA 3D fullscreen, not shown yet
	bool m_bNV3DOSDWait = false;      // m_strNV3DOSD says that 3D is on: it waits until the driver says so
	ULONGLONG m_ullNV3DOSDTime = 0;   // when to show it
	ULONGLONG m_ullWinStereoNoticeEnd = 0; // "no 3D" is on the screen until then: the file name does not replace it
	ULONGLONG m_ullNV3DAltTab = 0;    // Alt+Tab was last seen in the NVIDIA 3D fullscreen
	bool m_bNV3DOwnForeground = false; // the player was the active program in this NVIDIA 3D fullscreen
	// Stereo 3D "Frame packed (custom 1920x2205 resolution)": the HDMI frame packed layout as a normal display mode,
	// switched to while fullscreen. Shares ApplyFramePackedDispMode/RestoreFramePackedDispMode with the NV mode.
	bool IsFramePackedCustom() const;
	void UpdateFramePackedCustomDispMode();
	// Stereo 3D "Frame packed (AMD, Intel before 12th Gen)": selected and the EVR (CP) renderer is in use (it never steps aside: it
	// picks a matching stereo display mode itself, so the 24 fps rule of the other frame packed modes does not apply)
	bool IsFramePackedWin() const;

	// "Step aside": the two frame packed modes need a 23.976 / 24 Hz display. A plain video file (not a disc) with another
	// frame rate is shown as it is instead (as with the Mono mode); s.iStereo3DMode is not changed. Decided per file in OpenMedia.
	bool   m_bFPStepAside = false;
	double m_dFPStepAsideFps = 0.0;
	bool   ComputeFPStepAside(int iMode, const OpenFileData* pFileData, double& dFps); // no side effects besides the MediaInfo read
	void   SetFPStepAside(bool bStepAside, double dFps);
	void   ShowFPStepAsideOSD();
	static double GetFileFrameRate(const CStringW& path, bool* pbOpened = nullptr); // MediaInfo: 0.0 if unknown

	// Stereo 3D source layout (side by side / top-bottom file) for the MPC-3D output modes (renderer: Stereo3DSettings::iSourceLayout)
	int  m_iStereo3DDetected = 0;          // STEREO3D_SRC_*: layout found in the opened file (stream property, else file name)
	bool m_bStereo3DMvcUndecoded = false;  // the file has a Blu-ray 3D (MVC) stream, but the MPC video decoder plays only the base view (2D)
	bool HasMvcSourceStream();
	bool m_bStereo3DMvcActive = false;     // the MVC decoder outputs both eyes (top-bottom) for the opened file

	// Fullscreen picture split by the TV (side by side / top-bottom, STEREO3D_OSDSPLIT_*): the controls, messages and pointer are
	// drawn by the renderer once per eye. The real control bars stay where they are, invisible (alpha 1) so clicks still reach them,
	// over a video window that fills the screen; the OSD draws a picture of them into its bitmap.
	int    m_iFSSplit = 0;
	bool   m_bFSSplitSoft = false; // a renderer other than EVR (CP): the OSD squeezes its bitmap per eye itself and draws the pointer
	bool   m_bFSSplitCursorHidden = false; // ShowCursor(FALSE) is in force
	CPoint m_ptFSSplitPointer = { -1, -1 };
	bool   m_bFSSplitPointerShown = false;
	DWORD  m_dwFSSplitBarsTick = 0;
	bool   m_bFSSplitBarsShown = false;
	int    CalcFullscreenSplit() const;
	void   UpdateFullscreenSplit(bool bForceOff = false);
	// custom 1920x2205: the bars, menus and the pointer stay in the first eye (1080 of the 2205 lines). Else the whole height.
	int    GetFSSplitHeight(int cy) const;
	bool   m_bFSSplitCursorClipped = false;
	void   ClipFSSplitCursor(bool bClip);
	void   SetFSSplitBarsInvisible(bool bInvisible);
	void   SetFSSplitSystemCursor(bool bShow);
	void   OnFSSplitTimer();
	void   SetFSSplitPopupsInvisible(bool bInvisible);
	bool   ForwardFSSplitMouse(const MSG* pMsg);
	bool   IsOverFSSplitBar(CPoint pt) const; // screen coordinates
public:
	int    GetFullscreenSplit() const { return m_iFSSplit; }
	// the split the OSD makes itself in its bitmap (renderers other than EVR (CP)), and the pointer it draws there (window pixels)
	int    GetFSSplitSoft(CPoint& pt, bool& bPointer) const { pt = m_ptFSSplitPointer; bPointer = m_bFSSplitPointerShown; return m_bFSSplitSoft ? m_iFSSplit : 0; }
	// the windows the OSD draws a picture of when the picture is split: the visible control bars and the fly bar
	void   GetFSSplitMirrorWindows(std::vector<HWND>& wnds) const;
	HWND   GetFlyBarHwnd() const;
	// MPC-3D: NVIDIA frame packing: the main window is laid out behind the exclusive fullscreen window with its bars the width of
	// the screen; the OSD draws their picture in place of its own seek bar and passes clicks on them on
	void   GetFPMirrorBars(std::vector<HWND>& wnds) const;
	// MPC-3D: Windows stereo: the 3D screen covers this window, so the bars, messages and menu are drawn in the picture, as above
	bool   IsWinStereoScreen() const { return m_bWinStereoControls; }
	// MPC-3D: the bars are drawn into the picture: the time tooltip of the seek bar is drawn there too (COSD::DrawHoverTip)
	void   ApplyStereo3DOffsets(); // the video offsets were changed in the options
	bool   IsSeekTipDrawn() const { return m_bWinStereoControls || m_bFPBarsLayout || m_iFSSplit; }
	CPlayerSeekBar& GetSeekBar() { return m_wndSeekBar; }
	CPlayerToolBar& GetToolBarCtl() { return m_wndToolBar; }
	// the 3D screen has to keep the focus (its fullscreen ends without it); it passes the keys on to this window
	CWnd*  SetFocus();
protected:
	bool  m_bWinStereoControls = false;
	void  UpdateWinStereoControls(bool bForceOff = false);
	bool  m_bFPBarsLayout = false; // while set, the window position is not recorded in the settings
	CRect m_rcFPBarsSaved;
	void  FPBarsLayout(bool bOn);
	void  FPBarsKeepLayout();
	bool m_bStereo3DUndetected = false;    // a plain file in which no layout was found (a kept layout applies)
	bool m_bStereo3DSourceCarried = false; // iStereo3DSource was kept from earlier files, not picked for this one
	int  GetEffectiveStereo3DSource() const;
	bool m_bStereo3DDetectedSwap = false;  // the detected layout has the right eye first
	bool m_bSubtitlePictureBased = false;  // the current subtitle stream is picture-based (VobSub, PGS/DVB): authored in the layout of the video
	bool m_bStereo3DReopen = false;        // the file is reopened by the player (renderer switch): keep the manual choice
	void DetectStereo3DSource();           // after the graph is built, plain files only
	void FillStereo3DSource(Stereo3DSettings& sets) const; // iSourceLayout / bSourceSwap from the setting, the detection and Swap Left/Right
	bool IsMPC3DOutputActive() const;      // one of the four MPC-3D output modes is in use
	bool IsMPC3DModeSelected() const;      // one of the four MPC-3D modes is selected and applies to the current file
	void ShowStereo3DSourceOSD(bool bAlways);
	void ApplyStereo3DSubtitles(bool bOSD); // after the subtitle layout choice: fill, push, repaint
	void ApplyStereo3DSource(bool bOSD);   // fill, push to the renderer, refresh the layout and the picture

	// MPC-3D: menu drawn inside the frame packed 3D picture (popup menus can't be shown in exclusive fullscreen)
	struct Menu3DEntry {
		UINT  id = 0;
		HMENU hSubMenu = nullptr;
		bool  bEnabled = true;
		bool  bSeparator = false;
	};
	struct Menu3DLevel {
		HMENU hMenu = nullptr;
		OSDMenu3DPanel panel;              // what the OSD draws (lines, highlight)
		std::vector<Menu3DEntry> entries;  // one per line
	};
	bool                     m_bMenu3D = false;
	std::vector<Menu3DLevel> m_Menu3DLevels;    // the first level, then the open flyouts; keys act on back()
	CPoint                   m_ptMenu3D = { -1, -1 }; // where the menu was opened (video window client coords)
	CPoint GetMenu3DCursorPos();
	void OpenMenu3D(CMenu* pMenu);
	Menu3DLevel BuildMenu3DLevel(HMENU hMenu);
	void OpenMenu3DFlyout(size_t level, int nSel);
	void ShowMenu3D();
	void CloseMenu3D();
	bool HandleMenu3DMessage(const MSG* pMsg);
	// MPC-3D: "Go To" inside the frame packed 3D picture: the time is typed, digits move in from the right like on a kitchen timer
	bool      m_bGoTo3D = false;
	CStringW  m_strGoTo3D;       // the digits, up to 6
	ULONGLONG m_tGoTo3D = 0;     // last key
	void ShowGoTo3D();
	bool HandleGoTo3DMessage(const MSG* pMsg);
	// Asks the video decoder whether it is decoding MVC (two views) for this file.
	bool IsStereo3DMvcActive();
	// Forces the display mode of the frame packed outputs (1920x1080 or 1920x2205 at 23.976 / 24 Hz) and reports it in strOSD.
	bool ApplyFramePackedDispMode(CString& strOSD, bool* pbChanged = nullptr);
	void RestoreFramePackedDispMode();
	void StartFrameCheck();
	void OnFrameCheckTimer();
	int m_nFrameCheckTicks = 0;
	int m_nFrameCheckRepairs = 0;
	bool m_bFrameCheckMoving = false; // the window keeps its size when the scaling changes now
	// Frame packed modes shrink the desktop of their monitor and Windows moves other applications' windows away and never back.
	// CaptureWindowPositions() runs just before such a display mode change (NV / custom: ApplyFramePackedDispMode, Windows stereo: the
	// renderer's WM_WINSTEREO_FS), ScheduleWindowPositionRestore() when the desktop mode is given back. The restore runs from a timer
	// chain that starts again with every WM_DISPLAYCHANGE and only acts when every captured monitor has its old desktop rect again.
	CWindowPositionKeeper m_WinPosKeeper;
	bool  m_bWinStereoFS = false;      // the Windows stereo presenter has (or is about to have) changed the display mode
	bool  m_bWinPosArmed = false;      // the restore timer chain is running
	int   m_nWinPosPass = 0;           // 0: waiting for the desktop, 1: first restore done, second one follows
	int   m_nWinPosWaitTicks = 0;
	void  CaptureWindowPositions();
	void  ScheduleWindowPositionRestore();
	// Windows stereo: the player's window is placed while the display still has the small 3D mode, where its place can be on the monitor
	// beside it; Windows then moves or resizes it. It is put back once more when the display has its desktop mode again.
	bool  m_bWinStereoBackPending = false;
	int   m_nWinStereoBackTicks = 0;
	CRect m_rcWinStereoBackMonitor;    // the monitor as it was before fullscreen, and its device name
	CString m_strWinStereoBackMonitor;
	void  OnWinStereoWindowTimer();
	void  OnWindowPositionTimer();
	void ShowFramePackedRendererWarning();
	void LeaveD3DFullscreenForDialog();
	// Display mode replaced by ApplyFramePackedDispMode: the desktop mode to give back (m_dmFPPrev on m_strFPMonitor).
	// m_bFPDispModeChanged is true only while that replacement is in force.
	bool		m_bFPDispModeChanged = false;
	int			m_nNV3DRecoverTries = 0;  // TIMER_NV3D_RECOVER: at most 6 tries in 2 minutes
	bool		m_bNV3DRecoverReenter = false; // TIMER_NV3D_RECOVER: fullscreen was left, enter it again
	bool		m_bNV3DRecoverVerify = false;  // TIMER_NV3D_RECOVER: fullscreen was entered again, check that 3D held
	bool		m_bNV3DRecoverPlay = false;    // TIMER_NV3D_RECOVER: play again once 3D is back
	REFERENCE_TIME	m_rtNV3DRecoverPos = -1; // TIMER_NV3D_RECOVER: where the video was paused (played again from 5 s earlier)
	bool		m_bNV3DRecoverPaused = false;  // TIMER_NV3D_RECOVER: paused once for this link loss (never again, the user may have pressed play)
	bool		m_bNV3DAbortWhilePlaying = false; // NVIDIA frame packed: playback was aborted by the lost device
	DWORD		m_dwNV3DRecoverTick = 0;
	// MPC-3D: the same recovery for all three frame packed modes (the m_bNV3D names are from the NVIDIA one)
	bool		m_bFPCustomModeOn = false; // the custom 1920x2205 mode was reached (a later different mode is a dropped link)
	bool		m_bWinStereoLost = false;  // the Windows stereo renderer lost its 3D fullscreen while the player was in front
	bool		m_bFPRewound = false;      // TIMER_NV3D_RECOVER: the 5 s rewind was done already for this loss
	bool		m_bFPRewindDue = false;    // TIMER_NV3D_RECOVER: fullscreen is back, rewind once the device has settled
	int			m_nFPPlayStage = 0;        // TIMER_NV3D_RECOVER after the rewind: 1 waiting for the paused seek, 2 checking that it plays
	int			m_nFPPlayTicks = 0;
	int			m_nFPPlayTries = 0;
	bool		FPRecoverLost(dispmode& cur);
	bool		FPRecoverCanEnter();
	void		FPRecoverPauseNow(LPCWSTR pszWhy);
	// the monitor ApplyFramePackedDispMode() chose, used by CreateFullScreenWindow() (cleared when the mode is given back)
	CString		m_strFPFullscreenMonitor;
	// Windows stereo: the monitor the player window was last on (OnMove)
	HMONITOR	m_hWinStereoLastMonitor = nullptr;
	// Frame packed NV / Windows stereo: Windows moves the windows of other applications when the display mode changes and does not let this
	// (normal) process put the windows of administrator programs back, so those are looked for and reported in a message box before
	// exclusive fullscreen: ConfirmElevatedBeforeFullscreen().
	bool		IsFramePackedDispModeSelected() const;
	// the File layout "Auto" menu text: plain (as loaded from the menu resource) or naming the detected layout
	CString		m_strStereo3DAutoText;
	// the Stereo 3D mode "Auto" menu text as loaded from the menu resource (it then names what Auto does for a 3D file)
	CString		m_strStereo3DModeAutoText;
	CString		GetStereo3DAutoText() const;
	void		RefreshPausedPicture();
	bool		m_bEscPausedDisc = false; // NVIDIA / custom resolution frame packed: Esc paused a disc and left fullscreen; until it plays again
	// Windows stereo: an AV receiver or TV switched off and on
	bool		m_bWinStereoLock = false;       // Windows was locked during 3D fullscreen: go back to it after unlocking
	bool		m_bWinStereoLockPlay = false;   // it was playing then
	bool		m_bWinStereoUnlockEntered = false;
	int			m_nWinStereoUnlockTicks = 0;
	void		OnWinStereoUnlockTimer();
	bool		m_bWinStereoLink = false;       // the link dropped; TIMER_WINSTEREO_LINK owns the recovery until the monitor is back
	bool		m_bWinStereoLinkToggle = false; // the recovery itself leaves fullscreen (the user leaving it ends the recovery)
	int			m_nWinStereoLinkTries = 0;
	ULONGLONG	m_ullWinStereoLinkTick = 0;     // the last change of the link
	ULONGLONG	m_ullWinStereoLinkStart = 0;
	REFERENCE_TIME	m_rtWinStereoLinkStopped = -1; // where the video really stopped (it runs on for up to 2 s after the pause)
	CString		m_strWinStereoMonitorPath;      // device interface path of the monitor of the 3D screen
	dispmode	m_dmWinStereoScreen;            // its display mode in 3D
	HDEVNOTIFY	m_hMonitorNotify = nullptr;
	int			m_nWinStereoRepaints = 0; // paused repaints left (TIMER_WINSTEREO_REPAINT)
	bool		m_bElevatedBoxOpen = false;     // the box is open now (no second one)
	std::vector<HWND> m_AcceptedElevatedWnds;   // maximized administrator windows the user accepted ("Continue anyway") before going fullscreen
	bool		m_bSkipElevatedFSCheck = false; // fullscreen entry while a file is being opened (launch in fullscreen): no box then
	bool		ConfirmElevatedBeforeFullscreen(bool bBorderless = false);
	bool		FindElevatedToMove(bool bBorderless, std::vector<std::wstring>& exeNames, std::vector<HWND>& wnds);
	bool		AsksBorderlessMove(bool bAnySource = false); // AMD mode: the borderless message is due
	bool		m_bAMDSoundAccepted = false;    // "Continue" was pressed in this session
	bool		IsStereo3DSourceLoaded();
	bool		ConfirmAMDSoundBeforeFullscreen();
	bool		m_bAMDScreenAccepted = false;   // borderless or exclusive was chosen in this session
	bool		NeedsAMDScreenChoice(int iMode, bool& bMain, bool& bRegistryDone, bool bAnySource = false); // iMode: STEREO3D_FRAMEPACKED_WIN or _NV
	void		OnAMDScreenAskTimer();
	bool		ConfirmAMDScreenBeforeFullscreen(int iMode);
	bool		m_bNVSetupAccepted = false;     // "Continue" was pressed in this session
	bool		ConfirmNVSetupBeforeFullscreen();
public:
	void		OnUpdateChecked(const struct UpdateResult& result); // the update check has ended
private:
	void		RestartInFullscreen();
	bool	IsFullscreenMonitorNvidia();    // is it connected to an NVIDIA card?
	HMONITOR	GetFullscreenMonitor();         // the monitor that goes fullscreen
	bool		m_bBoxPaused = false;           // the video waits for a box
	void		OpenReadme(HWND hOwner, LPCWSTR section);
	void		OnReadmeFrontTimer();
	int			m_nReadmeFrontTicks = 0;
	void		StartCursorKeeper();            // Windows can move the mouse pointer to the main display when the display mode changes
	void		OnCursorKeeperTimer();
	CPoint		m_ptCursorLast;
	CRect		m_rcCursorMonitor;
	CString		m_strCursorMonitor;
	DWORD		m_dwCursorTick = 0;             // of the last look at the pointer
	bool		m_bCursorKeeper = false;
	DWORD		m_dwCursorStart = 0;
	DWORD		m_dwCursorEnd = 0;
	void		ResumeAfterBox();
	HRESULT		ShowPausedTaskDialog(const struct _TASKDIALOGCONFIG& tdc, int& nButton, BOOL& bChecked, int nKeepPausedButton = 0, int nKeepPausedButton2 = 0);
	bool		m_bFullscreenAfterLoad = false; // fullscreen was asked for while the file was being opened: the boxes need the loaded file
public:
	static bool	IsRealExclusiveOn(bool bRemembered);
	static void	SetRealExclusive(bool bOn);
	enum { HIDDENMSG_AMDSCREEN, HIDDENMSG_ELEVATED, HIDDENMSG_AMDSOUND, HIDDENMSG_BORDERLESSMOVE, HIDDENMSG_NVSETUP };
	std::vector<std::pair<int, CString>> GetHiddenMessages() const;
	void		ShowHiddenMessageAgain(int id);
	void		OpenReadmeFromBox(HWND hBox, LPCWSTR section);
private:
	dispmode	m_dmFPPrev;
	CString		m_strFPMonitor;

	MPC_LOADSTATE	m_eMediaLoadState;
	bool			m_bClosingState;
	bool			m_bAudioOnly;

	BOOL			m_bNextIsOpened = FALSE;

	CString					m_LastOpenFile;
	std::unique_ptr<OpenMediaData> m_lastOMD;

	CString m_LastOpenBDPath, m_BDLabel;
	HMONITOR m_LastWindow_HM;

	double m_PlaybackRate;

	double m_ZoomX, m_ZoomY, m_PosX, m_PosY;
	int m_iDefRotation;

	struct {
		SessionInfo Session;           // data for history

		CStringW FileName;             // file name without path
		CStringW RenderedPath;         // real path to media data (relevant for YouTube and others)
		bool     bUpdateTitle = false; // radio broadcast is possible and the title change should be checked

		void Clear() {
			Session.NewPath(L"");
			FileName.Empty();
			RenderedPath.Empty();
			bUpdateTitle = false;
		}
	} m_PlaybackInfo;
	SessionInfo& m_SessionInfo = m_PlaybackInfo.Session; // data for history

	DVD_DOMAIN m_iDVDDomain;
	DWORD m_iDVDTitle = 0;
	DWORD m_iDVDTitleForHistory = 0;
	bool m_bDVDStillOn    = false;
	bool m_bDVDRestorePos = false;
	std::vector<CStringW> m_RecentPaths; // used in SetupRecentFilesSubMenu and OnRecentFile
	std::list<SessionInfo> m_FavFiles;   // used in SetupFavoritesSubMenu and OnFavoritesFile
	std::list<SessionInfo> m_FavDVDs;    // used in SetupFavoritesSubMenu and OnFavoritesDVD

	LPCWSTR GetFileNameOrTitleOrPath() {
		return
			m_PlaybackInfo.FileName.GetLength() ? m_PlaybackInfo.FileName.GetString() :
			m_SessionInfo.Title.GetLength() ? m_SessionInfo.Title.GetString() :
			m_SessionInfo.Path.GetString();
	}
	LPCWSTR GetTitleOrFileNameOrPath() {
		return
			m_SessionInfo.Title.GetLength() ? m_SessionInfo.Title.GetString() :
			m_PlaybackInfo.FileName.GetLength() ? m_PlaybackInfo.FileName.GetString() :
			m_SessionInfo.Path.GetString();
	}

	bool m_bOpening = false;

	void CheckMediaInfoFps(const OpenFileData* pFileData, const OpenDVDData* pDVDData);
	CStringW CheckOpenYtDlp(OpenFileData& ofd);

	// Operations
	bool OpenMediaPrivate(std::unique_ptr<OpenMediaData>& pOMD);
	void CloseMediaPrivate();
	void DoTunerScan(TunerScanData* pTSD);

	CWnd *GetModalParent() { return this; }

	CString OpenCreateGraphObject(OpenMediaData* pOMD);
	CString OpenFile(OpenFileData* pOFD, const CStringW& youtubeUrl);
	CString OpenDVD(OpenDVDData* pODD);
	CString OpenCapture(OpenDeviceData* pODD);
	HRESULT OpenBDAGraph();
	void OpenCustomizeGraph();
	void OpenSetupVideo();
	void OpenSetupAudio();
	void OpenSetupAudioStream();
	void OpenSetupSubStream(OpenMediaData* pOMD);
	void OpenSetupInfoBar();
	void OpenSetupStatsBar();
	void OpenSetupStatusBar();
	// void OpenSetupToolBar();
	void OpenSetupCaptureBar();

	void AutoChangeMonitorMode();
	double m_dMediaInfoFPS;
	bool m_bNeedAutoChangeMonitorMode = false;

	bool GraphEventComplete();

	CGraphThread* m_pGraphThread;
	bool m_bOpenedThruThread;

	void LoadKeyFrames();
	std::vector<REFERENCE_TIME> m_kfs;

	bool m_fOpeningAborted;
	bool m_bWasSnapped;

	UINT	m_flastnID;
	bool	m_bfirstPlay;

	struct touchPoint {
		LONG  x_start = 0;
		LONG  y_start = 0;
		LONG  x_end   = 0;
		LONG  y_end   = 0;
		DWORD dwID    = DWORD_MAX;
	};

	struct touchScreen {
		#define MAXTOUCHPOINTS 10

		touchPoint point[MAXTOUCHPOINTS];
		bool moving = false;

		int FindById(const DWORD dwID) const {
			for (int i = 0; i < MAXTOUCHPOINTS; i++) {
				if (point[i].dwID == dwID) {
					return i;
				}
			}

			return -1;
		}

		const int Add(const DWORD dwID, const LONG x, const LONG y) {
			if (FindById(dwID) == -1) {
				for (int i = 0; i < MAXTOUCHPOINTS; i++) {
					if (point[i].dwID == DWORD_MAX) {
						point[i].dwID    = dwID;
						point[i].x_start = x;
						point[i].y_start = y;

						return i;
					}
				}
			}

			return -1;
		}

		const int Down(const DWORD dwID, const LONG x, const LONG y) {
			const int index = FindById(dwID);
			if (index != -1) {
				point[index].x_end = x;
				point[index].y_end = y;
			}

			return index;
		}

		const int Count() {
			int cnt = 0;
			for (int i = 0; i < MAXTOUCHPOINTS; i++) {
				if (point[i].dwID != DWORD_MAX) {
					cnt++;
				}
			}

			return cnt;
		}

		const int CountEnd() {
			int cnt = 0;
			for (int i = 0; i < MAXTOUCHPOINTS; i++) {
				if (point[i].dwID != DWORD_MAX && point[i].x_end != 0) {
					cnt++;
				}
			}

			return cnt;
		}

		const bool Delete(const DWORD dwID) {
			const int index = FindById(dwID);
			return Delete(index);
		}

		const bool Delete(const int index) {
			if (index >= 0 && index < MAXTOUCHPOINTS
					&& point[index].dwID != DWORD_MAX) {
				point[index].x_start = 0;
				point[index].y_start = 0;
				point[index].x_end   = 0;
				point[index].y_end   = 0;
				point[index].dwID    = DWORD_MAX;

				return true;
			}
			return false;
		}

		void Empty() {
			for (int i = 0; i < MAXTOUCHPOINTS; i++) {
				point[i].x_start = 0;
				point[i].y_start = 0;
				point[i].x_end   = 0;
				point[i].y_end   = 0;
				point[i].dwID    = DWORD_MAX;
			}

			moving = false;
		}
	};
	touchScreen m_touchScreen;

public:
	BOOL OpenCurPlaylistItem(REFERENCE_TIME rtStart = INVALID_TIME, BOOL bAddRecent = TRUE);
	BOOL OpenFile(const CString fname, REFERENCE_TIME rtStart = INVALID_TIME, BOOL bAddRecent = TRUE);
	void OpenMedia(std::unique_ptr<OpenMediaData> pOMD);
	void PlayFavoriteFile(SessionInfo fav);
	void PlayFavoriteDVD(SessionInfo fav);
	bool ResizeDevice();
	bool ResetDevice();
	bool DisplayChange();
	void CloseMedia(BOOL bNextIsOpened = FALSE);
	void StartTunerScan(std::unique_ptr<TunerScanData>& pTSD);
	void StopTunerScan();

	void AddCurDevToPlaylist();

	bool m_bTrayIcon;
	void ShowTrayIcon(bool fShow);
	void SetTrayTip(const CStringW& str);

	CSize GetVideoSize();

	COLORREF ColorBrightness(int lSkale, COLORREF color);

	void ToggleFullscreen(bool fToNearest, bool fSwitchScreenResWhenHasTo);
	void ToggleD3DFullscreen(bool fSwitchScreenResWhenHasTo);

	void MoveVideoWindow(bool bShowStats = false, bool bForcedSetVideoRect = false);
	void SetPreviewVideoPosition();

	void RepaintVideo(const bool bForceRepaint = false);
	void HideVideoWindow(bool fHide);

	OAFilterState GetMediaState();
	REFERENCE_TIME GetPos(), GetDur();
	bool GetNeighbouringKeyFrames(REFERENCE_TIME rtTarget, std::pair<REFERENCE_TIME, REFERENCE_TIME>& keyframes) const;
	REFERENCE_TIME const GetClosestKeyFrame(REFERENCE_TIME rtTarget);
	void SeekTo(REFERENCE_TIME rt, bool bShowOSD = true);
	bool ValidateSeek(REFERENCE_TIME rtPos, REFERENCE_TIME rtStop);
	void MatroskaLoadKeyFrames();

	bool GetBufferingProgress(int* Progress = nullptr);

	void ApplySubpicSettings();
	void ApplyExraRendererSettings();

	// subtitle streams order function
	bool LoadSubtitle(const CExtraFileItem& subItem, ISubStream **actualStream = nullptr, bool bAutoLoad = true);

	void UpdateSubtitle(bool fDisplayMessage = false, bool fApplyDefStyle = false);
	void SetSubtitle(ISubStream* pSubStream, int iSubtitleSel = -1, bool fApplyDefStyle = false);
	void ReplaceSubtitle(ISubStream* pSubStreamOld, ISubStream* pSubStreamNew);
	void InvalidateSubtitle(DWORD_PTR nSubtitleId = -1, REFERENCE_TIME rtInvalidate = -1);
	void ReloadSubtitle();
	void ToggleSubtitleOnOff(bool bDisplayMessage = false);

	void UpdateSubDefaultStyle();

	void SetAudioTrackIdx(int index);
	void SetSubtitleTrackIdx(int index);

	int  GetAudioTrackIdx();
	int  GetSubtitleTrackIdx();

	bool m_bToggleShader;
	bool m_bToggleShaderScreenSpace;
	std::list<ShaderC> m_ShaderCashe;
	ShaderC* GetShader(LPCWSTR label, bool bD3D11);
	bool SaveShaderFile(ShaderC* shader, bool bD3D11);
	bool DeleteShaderFile(LPCWSTR label, bool bD3D11);
	void TidyShaderCashe();
	void SetShaders();

	// capturing
	bool m_bCapturing;
	HRESULT BuildCapture(IPin* pPin, IBaseFilter* pBF[3], const GUID& majortype, AM_MEDIA_TYPE* pmt); // pBF: 0 buff, 1 enc, 2 mux, pmt is for 1 enc
	bool BuildToCapturePreviewPin(
		IBaseFilter* pVidCap, IPin** pVidCapPin, IPin** pVidPrevPin,
		IBaseFilter* pAudCap, IPin** pAudCapPin, IPin** pAudPrevPin);
	bool BuildGraphVideoAudio(int fVPreview, bool fVCapture, int fAPreview, bool fACapture);
	bool StartCapture();
	bool StopCapture();

	bool DoAfterPlaybackEvent();
	void ParseDirs(std::list<CString>& sl);
	int SearchInDir(const bool bForward);

	virtual BOOL PreCreateWindow(CREATESTRUCT& cs);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	virtual BOOL OnCmdMsg(UINT nID, int nCode, void* pExtra, AFX_CMDHANDLERINFO* pHandlerInfo);
	virtual void RecalcLayout(BOOL bNotify = TRUE);

	BOOL OnTouchInput(CPoint pt, int nInputNumber, int nInputsCount, PTOUCHINPUT pInput);

	LPCWSTR GetTextForBar(int style);
	void UpdateTitle();

	// Dvb capture
	void DisplayCurrentChannelOSD();
	void DisplayCurrentChannelInfo();

	bool CheckABRepeat(REFERENCE_TIME& aPos, REFERENCE_TIME& bPos, bool& aEnabled, bool& bEnabled);
	void PerformABRepeat();
	void DisableABRepeat();

	// Implementation
public:
	virtual ~CMainFrame();
#ifdef _DEBUG
	virtual void AssertValid() const;
	virtual void Dump(CDumpContext& dc) const;
#endif

private: // control bar embedded members

	CChildView m_wndView;

	CPlayerSeekBar m_wndSeekBar;
	CPlayerInfoBar m_wndInfoBar;
	CPlayerInfoBar m_wndStatsBar;
	CPlayerStatusBar m_wndStatusBar;
	std::vector<CControlBar*> m_bars;

	CPlayerSubresyncBar m_wndSubresyncBar;
	CPlayerCaptureBar m_wndCaptureBar;
	CPlayerNavigationBar m_wndNavigationBar;
	CPlayerShaderEditorBar m_wndShaderEditorBar;
	std::vector<CSizingControlBar*> m_dockingbars;

	std::vector<CSizingControlBar*> m_dockingbarsVisible;

	std::unique_ptr<CHistoryDlg> m_pHistoryDlg;

	CFileDropTarget m_fileDropTarget;
	// TODO
	DROPEFFECT OnDragEnter(COleDataObject* pDataObject, DWORD dwKeyState, CPoint point);
	DROPEFFECT OnDragOver(COleDataObject* pDataObject, DWORD dwKeyState, CPoint point);
	BOOL OnDrop(COleDataObject* pDataObject, DROPEFFECT dropEffect, CPoint point);
	DROPEFFECT OnDropEx(COleDataObject* pDataObject, DROPEFFECT dropDefault, DROPEFFECT dropList, CPoint point);
	void OnDragLeave();
	DROPEFFECT OnDragScroll(DWORD dwKeyState, CPoint point);

	const UINT CF_URLA = RegisterClipboardFormatW(CFSTR_INETURLA);
	const UINT CF_URLW = RegisterClipboardFormatW(CFSTR_INETURLW);
	void DropFiles(std::list<CString>& slFiles);

	void RestoreControlBars();
	void SaveControlBars();

	// Generated message map functions

	DECLARE_MESSAGE_MAP()

public:
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnDestroy();
	HANDLE m_hWatchdogStop = nullptr; // MPC-3D: ends a hung player that holds exclusive fullscreen (see StartFullscreenWatchdog)
	std::thread m_WatchdogThread;
	void StartFullscreenWatchdog();
	void StopFullscreenWatchdog();
	void UpdateFPWatchdog();

	afx_msg LRESULT OnTaskBarRestart(WPARAM, LPARAM);
	afx_msg LRESULT OnNotifyIcon(WPARAM, LPARAM);
	afx_msg LRESULT OnTaskBarThumbnailsCreate(WPARAM, LPARAM);
	afx_msg LRESULT OnQueryCancelAutoPlay(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnDwmSendIconicThumbnail(WPARAM, LPARAM);
	afx_msg LRESULT OnDwmSendIconicLivePreviewBitmap(WPARAM, LPARAM);
	afx_msg void OnSetFocus(CWnd* pOldWnd);
	afx_msg void OnGetMinMaxInfo(MINMAXINFO* lpMMI);

	afx_msg void ClipRectToMonitor(LPRECT prc);
	int snap_x, snap_y;
	BOOL m_bWndZoomed;
	RECT rc_forceNP;

	afx_msg void OnEnterSizeMove();
	afx_msg void OnMoving(UINT fwSide, LPRECT pRect);
	afx_msg void OnMove(int x, int y);
	afx_msg void OnSizing(UINT nSide, LPRECT pRect);
	afx_msg void OnSize(UINT nType, int cx, int cy);

	afx_msg void OnDisplayChange();
	afx_msg void OnWindowPosChanging(WINDOWPOS* lpwndpos);
	afx_msg BOOL OnQueryEndSession();
	afx_msg void OnEndSession(BOOL bEnding);
	CStringW GetReopenParams();

	LRESULT OnDpiChanged(WPARAM wParam, LPARAM lParam);
	LRESULT OnDwmCompositionChanged(WPARAM wParam, LPARAM lParam);

	afx_msg void OnSysCommand(UINT nID, LPARAM lParam);
	afx_msg void OnActivateApp(BOOL bActive, DWORD dwThreadID);
	afx_msg LRESULT OnAppCommand(WPARAM wParam, LPARAM lParam);
	afx_msg void OnRawInput(UINT nInputcode, HRAWINPUT hRawInput);

	afx_msg LRESULT OnHotKey(WPARAM wParam, LPARAM lParam);

	afx_msg void OnTimer(UINT_PTR nIDEvent);

	afx_msg LRESULT OnGraphNotify(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnResizeDevice(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnResetDevice(WPARAM wParam, LPARAM lParam);

	afx_msg LRESULT OnPostOpen(WPARAM wParam, LPARAM lParam);

	afx_msg void SaveAppSettings();

	BOOL MouseMessage(UINT id, UINT nFlags, CPoint point);

	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnLButtonDblClk(UINT nFlags, CPoint point);
	afx_msg void OnMButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnMButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnRButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnRButtonUp(UINT nFlags, CPoint point);
	afx_msg LRESULT OnXButtonDown(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnXButtonUp(WPARAM wParam, LPARAM lParam);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnMouseHWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);

	afx_msg void OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);

	afx_msg void OnInitMenu(CMenu* pMenu);
	afx_msg void OnInitMenuPopup(CMenu* pPopupMenu, UINT nIndex, BOOL bSysMenu);
	afx_msg void OnUnInitMenuPopup(CMenu* pPopupMenu, UINT nFlags);

	BOOL OnMenu(CMenu* pMenu);
	afx_msg void OnMenuPlayerShort();
	afx_msg void OnMenuPlayerLong();
	afx_msg void OnMenuFilters();

	afx_msg void OnMenuNavAudio();
	afx_msg void OnMenuNavSubtitle();
	afx_msg void OnMenuNavAudioOptions();
	afx_msg void OnMenuNavSubtitleOptions();
	afx_msg void OnMenuNavJumpTo();
	afx_msg void OnMenuRecentFiles();
	afx_msg void OnMenuFavorites();
	afx_msg void OnUpdateMenuNavSubtitle(CCmdUI* pCmdUI);
	afx_msg void OnUpdateMenuNavAudio(CCmdUI* pCmdUI);
	afx_msg void OnMenuAfterPlayback();

	afx_msg void OnUpdatePlayerStatus(CCmdUI* pCmdUI);

	afx_msg void OnBossKey();

	afx_msg void OnStreamAudio(UINT nID);
	afx_msg void OnStreamSub(UINT nID);
	afx_msg void OnStreamSubOnOff();
	afx_msg void OnStreamVideo(UINT nID);

	// menu item handlers

	afx_msg void OnFileOpenQuick();
	afx_msg void OnFileOpenMedia();
	afx_msg void OnUpdateFileOpen(CCmdUI* pCmdUI);

	LRESULT OnMPCVRSwitchFullscreen(WPARAM wParam, LPARAM lParam);
	LRESULT OnDXVAStateChange(WPARAM wParam, LPARAM lParam);

private:
	std::mutex m_mutex_cmdLineQueue;
	std::deque<std::vector<BYTE>> m_cmdLineQueue;
	LRESULT HandleCmdLine(WPARAM wParam, LPARAM lParam);
	CAMEvent m_EventCmdLineQueue;
	CAMEvent m_ExitCmdLineQueue;
	std::thread cmdLineThread;
	void cmdLineThreadFunction();
	afx_msg BOOL OnCopyData(CWnd* pWnd, COPYDATASTRUCT* pCopyDataStruct);

	CMPC_Lcd m_Lcd;

	LRESULT OnRestore(WPARAM wParam, LPARAM lParam);

public:
	afx_msg void OnFileOpenDVD();
	afx_msg void OnFileOpenIso();
	afx_msg void OnFileOpenDevice();
	afx_msg void OnFileOpenCD(UINT nID);
	afx_msg void OnFileReOpen();
	afx_msg void OnFileSaveAs();
	afx_msg void OnUpdateFileSaveAs(CCmdUI* pCmdUI);
	afx_msg void OnFileSaveImage();
	afx_msg void OnUpdateFileSaveImage(CCmdUI* pCmdUI);
	afx_msg void OnAutoSaveImage();
	afx_msg void OnAutoSaveDisplay();
	afx_msg void OnCopyImage();
	afx_msg void OnFileSaveThumbnails();
	afx_msg void OnUpdateFileSaveThumbnails(CCmdUI* pCmdUI);
	afx_msg void OnFileLoadSubtitle();
	afx_msg void OnUpdateFileLoadSubtitle(CCmdUI* pCmdUI);
	afx_msg void OnFileSaveSubtitle();
	afx_msg void OnUpdateFileSaveSubtitle(CCmdUI* pCmdUI);
	afx_msg void OnFileLoadAudio();
	afx_msg void OnUpdateFileLoadAudio(CCmdUI* pCmdUI);
	afx_msg void OnFileProperties();
	afx_msg void OnUpdateFileProperties(CCmdUI* pCmdUI);
	afx_msg void OnFileClosePlaylist();
	afx_msg void OnFileCloseMedia(); // no menu item
	afx_msg void OnUpdateFileClose(CCmdUI* pCmdUI);
	afx_msg void OnRepeatForever();
	afx_msg void OnUpdateRepeatForever(CCmdUI* pCmdUI);
	afx_msg void OnABRepeat(UINT nID);
	afx_msg void OnUpdateABRepeat(CCmdUI* pCmdUI);

	afx_msg void OnViewCaptionmenu();
	afx_msg void OnViewNavigation();
	afx_msg void OnUpdateViewCaptionmenu(CCmdUI* pCmdUI);
	afx_msg void OnUpdateViewNavigation(CCmdUI* pCmdUI);
	afx_msg void OnViewControlBar(UINT nID);
	afx_msg void OnUpdateViewControlBar(CCmdUI* pCmdUI);
	afx_msg void OnViewSubresync();
	afx_msg void OnUpdateViewSubresync(CCmdUI* pCmdUI);
	afx_msg void OnViewPlaylist();
	afx_msg void OnUpdateViewPlaylist(CCmdUI* pCmdUI);
	afx_msg void OnViewCapture();
	afx_msg void OnUpdateViewCapture(CCmdUI* pCmdUI);
	afx_msg void OnViewShaderEditor();
	afx_msg void OnUpdateViewShaderEditor(CCmdUI* pCmdUI);
	afx_msg void OnViewMinimal();
	afx_msg void OnViewCompact();
	afx_msg void OnViewNormal();
	afx_msg void OnViewFullscreen();
	afx_msg void OnViewFullscreenSecondary();
	afx_msg void OnMoveWindowToPrimaryScreen();

	void ResetMenu();
	afx_msg void OnDrawItem(int nIDCtl, LPDRAWITEMSTRUCT lpDrawItemStruct);
	afx_msg void OnMeasureItem(int nIDCtl, LPMEASUREITEMSTRUCT lpMeasureItemStruct);

	afx_msg void OnViewZoom(UINT nID);
	afx_msg void OnUpdateViewZoom(CCmdUI* pCmdUI);
	afx_msg void OnViewZoomAutoFit();
	afx_msg void OnViewDefaultVideoFrame(UINT nID);
	afx_msg void OnUpdateViewDefaultVideoFrame(CCmdUI* pCmdUI);
	afx_msg void OnViewSwitchVideoFrame();
	afx_msg void OnViewKeepaspectratio();
	afx_msg void OnUpdateViewKeepaspectratio(CCmdUI* pCmdUI);
	afx_msg void OnViewCompMonDeskARDiff();
	afx_msg void OnUpdateViewCompMonDeskARDiff(CCmdUI* pCmdUI);
	afx_msg void OnViewPanNScan(UINT nID);
	afx_msg void OnUpdateViewPanNScan(CCmdUI* pCmdUI);
	afx_msg void OnViewPanNScanPresets(UINT nID);
	afx_msg void OnUpdateViewPanNScanPresets(CCmdUI* pCmdUI);
	afx_msg void OnViewRotate(UINT nID);
	afx_msg void OnViewFlip();
	afx_msg void OnViewAspectRatio(UINT nID);
	afx_msg void OnUpdateViewAspectRatio(CCmdUI* pCmdUI);
	afx_msg void OnViewAspectRatioNext();
	// Stereo 3D menu mode -> MVC decoder output mode. FGManager.cpp keeps its own copy of this mapping for the first graph
// build; change both together.
	static int GetStereo3DMvcOutputMode(int iStereo3DMode);
	int GetStereo3DTransform(int iStereo3DMode, BOOL bMvcActive) const;
	afx_msg void OnUpdateViewStereo3DMode(CCmdUI* pCmdUI);
	afx_msg void OnViewStereo3DMode(UINT nID);
	afx_msg void OnUpdateViewSwapLeftRight(CCmdUI* pCmdUI);
	afx_msg void OnViewSwapLeftRight();
	afx_msg void OnUpdateViewStereo3DSource(CCmdUI* pCmdUI);
	afx_msg void OnViewStereo3DSource(UINT nID);
	afx_msg void OnUpdateViewStereo3DSubtitles(CCmdUI* pCmdUI);
	afx_msg void OnUpdateViewStereo3DSubtitleDepth(CCmdUI* pCmdUI);
	afx_msg void OnViewStereo3DSubtitles(UINT nID);
	afx_msg void OnViewStereo3DSubtitleDepth(UINT nID);
	afx_msg void OnUpdateViewStereo3DPerEye(CCmdUI* pCmdUI);
	bool IsStereo3DPerEyeUsable() const;
	afx_msg void OnViewStereo3DPerEye(UINT nID);
	afx_msg void OnViewOntop(UINT nID);
	afx_msg void OnUpdateViewOntop(CCmdUI* pCmdUI);
	afx_msg void OnViewOptions();
	afx_msg void OnUpdateViewTearingTest(CCmdUI* pCmdUI);
	afx_msg void OnViewTearingTest();
	afx_msg void OnUpdateViewDisplayStats(CCmdUI* pCmdUI);
	afx_msg void OnViewResetStats();
	afx_msg void OnViewDisplayStatsSC();

	afx_msg void OnUpdateViewD3DFullscreen(CCmdUI* pCmdUI);

	afx_msg void OnUpdateViewEnableFrameTimeCorrection(CCmdUI* pCmdUI);
	afx_msg void OnViewVSync();
	afx_msg void OnViewVSyncInternal();

	afx_msg void OnViewD3DFullScreen();
	afx_msg void OnViewResetDefault();
	afx_msg void OnUpdateViewResetDefault(CCmdUI* pCmdUI);

	afx_msg void OnViewEnableFrameTimeCorrection();
	afx_msg void OnViewVSyncOffsetIncrease();
	afx_msg void OnViewVSyncOffsetDecrease();
	afx_msg void OnUpdateShaderToggle1(CCmdUI* pCmdUI);
	afx_msg void OnUpdateShaderToggle2(CCmdUI* pCmdUI);
	afx_msg void OnShaderToggle1();
	afx_msg void OnShaderToggle2();
	afx_msg void OnViewRemainingTime();

	afx_msg void OnUpdateViewOSDLocalTime(CCmdUI* pCmdUI);
	afx_msg void OnViewOSDLocalTime();
	afx_msg void OnUpdateViewOSDFileName(CCmdUI* pCmdUI);
	afx_msg void OnViewOSDFileName();

	afx_msg void OnD3DFullscreenToggle();
	afx_msg void OnGotoSubtitle(UINT nID);
	afx_msg void OnShiftSubtitle(UINT nID);
	afx_msg void OnSubtitleDelay(UINT nID);

	afx_msg void OnPlayPlay();
	afx_msg void OnPlayPause();
	afx_msg void OnPlayPlayPause();
	afx_msg void OnPlayStop();
	afx_msg void OnUpdatePlayPauseStop(CCmdUI* pCmdUI);
	afx_msg void OnPlayFrameStep(UINT nID);
	afx_msg void OnUpdatePlayFrameStep(CCmdUI* pCmdUI);
	afx_msg void OnPlaySeek(UINT nID);
	afx_msg void OnPlaySeekBegin();
	afx_msg void OnPlaySeekKey(UINT nID); // no menu item
	afx_msg void OnUpdatePlaySeek(CCmdUI* pCmdUI);
	afx_msg void OnPlayGoto();
	afx_msg void OnUpdateGoto(CCmdUI* pCmdUI);
	afx_msg void SetPlayingRate(double rate);
	afx_msg void OnPlayChangeRate(UINT nID);
	afx_msg void OnUpdatePlayChangeRate(CCmdUI* pCmdUI);
	afx_msg void OnPlayResetRate();
	afx_msg void OnUpdatePlayResetRate(CCmdUI* pCmdUI);
	afx_msg void OnPlayChangeAudDelay(UINT nID);
	afx_msg void OnUpdatePlayChangeAudDelay(CCmdUI* pCmdUI);
	afx_msg void OnAudDelayOnOff();
	afx_msg void OnPlayFiltersCopyToClipboard();
	afx_msg void OnPlayFilters(UINT nID);
	afx_msg void OnUpdatePlayFilters(CCmdUI* pCmdUI);
	afx_msg void OnSelectShaders();

	afx_msg void OnMenuAudioOption();
	afx_msg void OnMenuSubtitlesOption();
	afx_msg void OnMenuSubtitlesEnable();
	afx_msg void OnUpdateSubtitlesEnable(CCmdUI* pCmdUI);
	afx_msg void OnMenuSubtitlesStyle();
	afx_msg void OnUpdateSubtitlesStyle(CCmdUI* pCmdUI);
	afx_msg void OnMenuSubtitlesReload();
	afx_msg void OnUpdateSubtitlesReload(CCmdUI* pCmdUI);
	afx_msg void OnMenuSubtitlesDefStyle();
	afx_msg void OnUpdateSubtitlesDefStyle(CCmdUI* pCmdUI);
	afx_msg void OnMenuSubtitlesForcedOnly();
	afx_msg void OnUpdateSubtitlesForcedOnly(CCmdUI* pCmdUI);
	afx_msg void OnStereoSubtitles(UINT nID);

	afx_msg void OnUpdateNavMixSubtitles(CCmdUI* pCmdUI);

	afx_msg void OnSelectStream(UINT nID);
	afx_msg void OnPlayVolume(UINT nID);
	afx_msg void OnPlayVolumeGain(UINT nID);
	afx_msg void OnAutoVolumeControl();
	afx_msg void OnPlayCenterLevel(UINT nID);
	afx_msg void OnPlayColor(UINT nID);
	afx_msg void OnAfterplayback(UINT nID);
	afx_msg void OnUpdateAfterplayback(CCmdUI* pCmdUI);

	afx_msg void OnNavigateSkip(UINT nID);
	afx_msg void OnUpdateNavigateSkip(CCmdUI* pCmdUI);
	afx_msg void OnNavigateSkipFile(UINT nID);
	afx_msg void OnUpdateNavigateSkipFile(CCmdUI* pCmdUI);
	afx_msg void OnNavigateMenu(UINT nID);
	afx_msg void OnUpdateNavigateMenu(CCmdUI* pCmdUI);
	afx_msg void OnNavigateAudio(UINT nID);
	afx_msg void OnNavigateSubpic(UINT nID);
	afx_msg void OnNavigateAngle(UINT nID);
	afx_msg void OnNavigateChapters(UINT nID);
	afx_msg void OnNavigateMenuItem(UINT nID);
	afx_msg void OnUpdateNavigateMenuItem(CCmdUI* pCmdUI);
	afx_msg void OnTunerScan();
	afx_msg void OnUpdateTunerScan(CCmdUI* pCmdUI);

	afx_msg void OnFavoritesAdd();
	afx_msg void OnUpdateFavoritesAdd(CCmdUI* pCmdUI);
	afx_msg void OnFavoritesQuickAdd();
	afx_msg void OnFavoritesOrganize();
	afx_msg void OnFavoritesFile(UINT nID);
	afx_msg void OnFavoritesDVD(UINT nID);
	afx_msg void OnShowHistory();
	afx_msg void OnRecentFileClear();
	afx_msg void OnUpdateRecentFileClear(CCmdUI* pCmdUI);
	afx_msg void OnRecentFile(UINT nID);

	afx_msg void OnHelpHomepage();
	afx_msg void OnHelpCheckForUpdate();
	//afx_msg void OnHelpDocumentation();
	afx_msg void OnHelpToolbarImages();
	//afx_msg void OnHelpDonate();

	// Subtitle position
	afx_msg void OnSubtitlePos(UINT nID);
	afx_msg void OnSubtitleSize(UINT nID);

	afx_msg void OnSubCopyClipboard();

	afx_msg void OnAddToPlaylistFromClipboard();

	afx_msg void OnChangeMouseEasyMove();

	afx_msg void OnPlaylistOpenFolder();

	afx_msg void OnClose();

	afx_msg void OnLanguage(UINT nID);

	CString UpdatePlayerStatus();

	void OnFilePostOpenMedia(std::unique_ptr<OpenMediaData>& pOMD);
	void OnFilePostCloseMedia();

	// Main Window
	CWnd*			m_pVideoWnd;
	CWnd*			m_pOSDWnd;

	CMPCGradient m_BackGroundGradient; // used in some toolbars

	CPlayerToolBar		m_wndToolBar;
	CPlayerPlaylistBar	m_wndPlaylistBar;
	CFlyBar				m_wndFlyBar;
	CPreView			m_wndPreView; // SmartSeek
	bool				m_bWndPreViewOn = false;

	bool m_bIsMadVRExclusiveMode = false;
	bool m_bIsMPCVRExclusiveMode = false;

	void CreateFlyBar();
	bool FlyBarSetPos();
	void DestroyFlyBar();

	void CreateOSDBar();
	bool OSDBarSetPos();
	void DestroyOSDBar();

	void ReleasePreviewGraph();
	HRESULT PreviewWindowHide();
	HRESULT PreviewWindowShow(REFERENCE_TIME rtCur2);
	bool CanPreviewUse();
	bool TogglePreview();

	CFullscreenWnd* m_pFullscreenWnd;
	HWND m_hFPCover = nullptr; // black window over the 3D screen while the display is out of the 3D mode; owned by m_pFullscreenWnd
	void ShowFPCover(const bool bShow);

	CSvgImage  m_svgFlybar;
	CSvgImage  m_svgTaskbarButtons;
	CImageList m_pTaskbarStateIconsImages;
	COSD       m_OSD;

	CString		GetSystemLocalTime();
	int			m_nCurSubtitle;
	long		m_lSubtitleShift;
	__int64		m_rtCurSubPos;

	YT_DLP		m_YtDlp;
	bool m_bYoutubeOpened = false;
	std::atomic_bool m_bYoutubeOpening = false;

	bool		m_bInOptions;
	bool		m_bStopTunerScan;

	MPC_LOADSTATE GetLoadState() { return m_eMediaLoadState; }
	void		SetLoadState(MPC_LOADSTATE iState);
	void		SetPlayState(MPC_PLAYSTATE iState);
	BOOL		CreateFullScreenWindow();
	void		SetupEVRColorControl();
	void		SetupVMR9ColorControl();
	void		SetColorControl(DWORD flags, int& brightness, int& contrast, int& hue, int& saturation);
	void		SetClosedCaptions(bool enable);
	LPCWSTR		GetDVDAudioFormatName(DVD_AudioAttributes& ATR) const;
	void		SetAudioDelay(REFERENCE_TIME rtShift);
	void		SetSubtitleDelay(int delay_ms);

	void		SetTimersPlay();
	void		KillTimersStop();

	// MPC API functions
	void		ProcessAPICommand(COPYDATASTRUCT* pCDS);
	void		SendAPICommand(MPCAPI_COMMAND nCommand, LPCWSTR fmt, ...);
	void		SendNowPlayingToApi();
	void		SendSubtitleTracksToApi();
	void		SendAudioTracksToApi();
	void		SendPlaylistToApi();
	afx_msg void OnFileOpenDirectory();

	void		SendCurrentPositionToApi(bool fNotifySeek = false);
	void		ShowOSDCustomMessageApi(MPC_OSDDATA *osdData);
	void		JumpOfNSeconds(int seconds);

	// Win 7 TaskBar/Thumbnail support
	ITaskbarList3* m_pTaskbarList;
	HRESULT		CreateThumbnailToolbar();
	HRESULT		UpdateThumbarButton();
	HRESULT		UpdateThumbnailClip();

	HRESULT		(__stdcall * m_pfnDwmSetIconicThumbnail)(HWND hwnd, HBITMAP hbmp, DWORD dwSITFlags);
	HRESULT		(__stdcall * m_pfnDwmSetIconicLivePreviewBitmap)(HWND hwnd, HBITMAP hbmp, __in_opt POINT *pptClient, DWORD dwSITFlags);
	HRESULT		(__stdcall * m_pfnDwmInvalidateIconicBitmaps)(HWND hwnd);
	BOOL		m_bDesktopCompositionEnabled = TRUE;

	HBITMAP		m_CaptureWndBitmap;
	bool		m_isWindowMinimized = false;

	HBITMAP		CreateCaptureDIB(const int x, const int y, const int w, const int h);
	void		CreateCaptureWindow();

	HRESULT		SetAudioPicture(BOOL show = TRUE);
	CComPtr<IWICBitmap> m_pMainBitmap;
	CComPtr<IWICBitmap> m_pMainBitmapSmall;

	HBITMAP		m_ThumbCashedBitmap;
	CSize		m_ThumbCashedSize;

	void		AddFavorite(bool bDisplayMessage = false, bool bShowDialog = true);

private:
	virtual LRESULT WindowProc(UINT message, WPARAM wParam, LPARAM lParam);
	void WTSRegisterSessionNotification();
	void WTSUnRegisterSessionNotification();

	CString m_OldMessage;
	void SetStatusMessage(const CString& msg);
	CString FillMessage();

	bool m_bValidDVDOpen;

	CComPtr<IBaseFilter> m_pBFmadVR;

	HMODULE m_hWtsLib;

	struct filepathtime_t {
		CStringW path;
		std::filesystem::file_time_type time;
		filepathtime_t(const CStringW& _path, std::filesystem::file_time_type _time)
			: path(_path)
			, time(_time)
		{}
	};
	std::vector<filepathtime_t> m_ExtSubFiles;
	std::vector<CStringW> m_ExtSubPaths;

	void subChangeNotifyThreadStart();
	void subChangeNotifySetupThread(std::vector<HANDLE>& handles);

	CAMEvent    m_EventSubChangeStopNotify;
	CAMEvent    m_EventSubChangeRefreshNotify;
	std::thread subChangeNotifyThread;
	void        subChangeNotifyThreadFunction();

	::CEvent m_hGraphThreadEventOpen;
	::CEvent m_hGraphThreadEventClose;

public:
	afx_msg UINT OnPowerBroadcast(UINT nPowerEvent, LPARAM nEventData);
	afx_msg void OnSessionChange(UINT nSessionState, UINT nId);
	afx_msg void OnSettingChange(UINT, LPCTSTR);

	void EnableShaders1(bool enable);
	void EnableShaders2(bool enable);

	CHdmvClipInfo::CPlaylist m_BDPlaylists;
	BOOL m_bIsBDPlay;

	// Blu-ray disc menus (libbluray)
	// Set while a Blu-ray disc is played with libbluray navigation (menus); null for plain playlists and all other media.
	std::unique_ptr<CBDNavigator> m_pBDNav;
	bool   m_bBDNavSwitch  = false; // the navigator is replacing the playlist: keep the disc mounted and the navigator running
	bool   m_bBDNavOpening = false; // a playlist asked for by the navigator is being opened
	bool   m_bNV3DKeepFS = false;    // frame packed 3D: a disc section switch keeps the fullscreen window, display mode and device
	CString m_strMountedImage;       // the disc image that is mounted (history entry of disc menus)
	CRect  m_rcBDVideo;             // video rectangle in the video window (for the menu mouse)
	CSize  m_szBDOverlay = { 1920, 1080 };
	// subtitles follow the disc's PG settings (unless "Let MPC-3D choose disc subtitles" is on)
	int    m_nBDPgEnable = -1;      // last value from the disc: 0 = off, 1 = on, -1 = none yet
	int    m_nBDPgStream = -1;      // last PG stream number from the disc: 1..255, 0xfff = none, -1 = none yet
	bool   m_bBDPgPending = false;  // a disc value came while the next playlist was still being taken over
	int    m_nBDSavedEnableSubs = -1; // the user's "Enabled" setting before the disc changed it, -1 = untouched
	void ApplyBDSubtitles();
	bool StartBDNavigator(const CString& bdmvFolder);
	void StopBDNavigator();
	void BDNavOpenPlaylist(int nPlaylist, REFERENCE_TIME rtStart);
	void ApplyBDOverlay();
	bool HandleBDNavMessage(const MSG* pMsg);
	bool GetBDNavMousePos(CPoint& pt);
	void ReopenCurrentAt(REFERENCE_TIME rtPos);
	afx_msg LRESULT OnBDNav(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnInfoNoJava(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnInfoNoFramePackedCustom(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnInfoWinStereo(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnDeviceChangeMsg(WPARAM wParam, LPARAM lParam);
	void WatchWinStereoMonitor();
	void OnWinStereoLinkTimer();
	afx_msg LRESULT OnWinStereoFS(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnFPWatchdogPing(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnRunOnUI(WPARAM wParam, LPARAM lParam);
	BOOL OpenBD(const CString& path, REFERENCE_TIME rtStart, BOOL bAddRecent);

	// TRUE if the file name is "index.bdmv"
	BOOL IsBDStartFile(const CString& path);
	BOOL IsBDPlsFile(const CString& path);
	// BD path can be supplemented with "index.bdmv" if necessary
	BOOL CheckBD(CString& path);

	// TRUE if the file name is "VIDEO_TS.IFO"
	BOOL IsDVDStartFile(const CString& path);
	// DVD path can be supplemented with "VIDEO_TS.IFO" if necessary
	BOOL CheckDVD(CString& path);

private:
	int			GetStreamCount(DWORD dwSelGroup);

	bool		IsLeftLongPressSpeedAvailable(UINT nFlags) const;
	void		BeginLeftLongPressSpeed(UINT nFlags, CPoint point);
	bool		CancelLeftLongPressSpeed(bool bRestoreRate);

	BOOL		m_bLeftMouseDown			= FALSE;
	BOOL		m_bLeftMouseDownFullScreen	= FALSE;
	bool		m_bLeftLongPressSpeedCandidate = false;
	bool		m_bLeftLongPressSpeedActive = false;
	bool		m_bLeftLongPressSpeedDelayedClick = false;
	CPoint		m_leftLongPressSpeedPoint;
	double		m_leftLongPressSpeedPreviousRate = 1.0;
	bool		m_bWaitingRButtonUp = false;

	int			m_nAudioTrackStored    = -1;
	int			m_nSubtitleTrackStored = -1;
	bool		m_bRememberSelectedTracks = true;

	bool		m_bUseReclock = false;

public:
	BOOL		CheckMainFilter(IBaseFilter* pBF);

	void		AddSubtitlePathsAddons(LPCWSTR FileName);
	void		AddAudioPathsAddons(LPCWSTR FileName);

	void		MakeBDLabel(CString path, CString& label, CString* pBDlabel = nullptr);
	void		MakeDVDLabel(CString path, CString& label, CString* pDVDlabel = nullptr);

	CString		GetCurFileName();
	CString		GetCurDVDPath(BOOL bSelectCurTitle = FALSE);

	GUID		GetTimeFormat();

	CColorControl	m_ColorControl;

	void		StopAutoHideCursor();
	void		StartAutoHideCursor();

	const bool	GetFromClipboard(std::list<CString>& sl) const;

	void		ShowControlBarInternal(CControlBar* pBar, BOOL bShow);

	void		SetColor();

private:
	CDiskImage	m_DiskImage;
	BOOL		m_bNeedUnmountImage = TRUE;
	BOOL		OpenIso(const CString& pathName, REFERENCE_TIME rtStart = INVALID_TIME);

	void		AddRecent(const CString& pathName);

	CStringW	GetVidPos();
	CStringW	CreateSnapShotFileName();

	REFTIME		GetAvgTimePerFrame(BOOL bUsePCAP = TRUE) const;

	BOOL		OpenYoutubePlaylist(const CString& url, BOOL bOnlyParse = FALSE);

	BOOL		AddSimilarFiles(std::list<CString>& fns);

	void		SetToolBarAudioButton();
	void		SetToolBarSubtitleButton();

	bool		CanSwitchD3DFS();

	bool		m_bAltDownClean = false;

	CComPropertySheet* m_pFilterPropSheet = nullptr;

	static inline CMainFrame* m_pThis = nullptr;
	static inline HHOOK m_MenuHook = nullptr;
	static LRESULT CALLBACK MenuHookProc(int nCode, WPARAM wParam, LPARAM lParam);

	bool m_bInMenu = false;

	bool IsNavigateSkipEnabled();

	CMediaControls m_CMediaControls;

	bool m_bIsLiveOnline = false;

	void SaveHistory();

	void Run();
	void Pause();
	void Stop();
};
