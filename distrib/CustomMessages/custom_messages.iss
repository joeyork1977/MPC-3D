;
; (C) 2009-2024 see Authors.txt
;
; This file is part of MPC-BE.
;
; MPC-BE is free software; you can redistribute it and/or modify
; it under the terms of the GNU General Public License as published by
; the Free Software Foundation; either version 3 of the License, or
; (at your option) any later version.
;
; MPC-BE is distributed in the hope that it will be useful,
; but WITHOUT ANY WARRANTY; without even the implied warranty of
; MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
; GNU General Public License for more details.
;
; You should have received a copy of the GNU General Public License
; along with this program.  If not, see <http://www.gnu.org/licenses/>.
;

; Do NOT translate your language's name
; Do NOT translate [name]
; Do NOT change the langid
; Keep the translations close to the English strings


[Messages]
;English
en.WelcomeLabel2=This will install [name] on your computer.%n%nIt is recommended that you close all other applications before continuing.
en.WinVersionTooLowError=[name] requires Windows 7 or newer to run.


[CustomMessages]
; comp=component, tsk=Task, msg=Message

;English (and default value)
langid=00000000
langcode=en
comp_mpciconlib=Icon Library
comp_mpcresources=Additional languages (English is always included)
comp_mpcbeshellext=Install the shell extension
comp_intel_msdk=MVC 3D decoder (for 3D Blu-ray and MVC 3D files)
task_info_hint=Select an item to see what it does.
task_longpaths_info=Windows normally limits a file's full path (folders and name) to 260 characters. This turns on Windows' own "long paths" setting, so MPC-3D and other programs that support it can open files with longer paths. It applies to the whole PC and stays on if MPC-3D is uninstalled. Only needed if a file with a very long path will not open.
task_updates_info=MPC-3D asks GitHub about once a week whether there is a new version, and tells you. It does not download or install anything by itself. You can change this in Options, Miscellaneous.
task_reset_info=Deletes the player's saved settings, so it starts with the defaults.
comp_info_hint=Select a component to see what it is for.
comp_main_info=The player itself, with English menus, libbluray for Blu-ray discs and menus, and the 3D output modes. Always installed.
comp_intel_msdk_info=Intel's software decoder for MVC, the 3D video format of 3D Blu-ray discs and of MVC 3D files (for example MakeMKV rips). Without it, these play in 2D only. Works with any graphics card.
comp_mpcresources_info=Menus and dialogs in other languages (Bulgarian, Chinese, French, German, Japanese, Russian, Spanish and more). Not needed if you use the player in English.
msg_DeleteSettings=Do you also want to delete MPC-3D settings?%n%nIf you plan on installing MPC-3D again then you do not have to delete them.
msg_NoD3DX9DLL_found=The latest DirectX runtime is not installed!%n%nPlease download and install the latest DirectX runtime June 2010 regardless of your operating system.
msg_SetupIsRunningWarning=MPC-3D setup is already running!
msg_simd_sse2=This build of MPC-3D requires a CPU with SSE2 extension support.%n%nYour CPU does not have those capabilities.
tsk_AllUsers=For all users
tsk_CurrentUser=For the current user only
tsk_Other=Other tasks:
tsk_CheckUpdates=Automatically check for updates
tsk_LongPathsEnable=Enable Windows 10 long paths support
tsk_ResetSettings=Reset settings
types_DefaultInstallation=Default installation
types_CustomInstallation=Custom installation
ViewChangelog=View Changelog
AssociationFormatsAV=Configuring associations with video and audio files:
AssociationFormats=Association with video and audio files
AssociationVideo=Association with video files
AssociationAudio=Association with audio files
AssociationPlaylist=Association with playlists
AutoPlayType=Auto play:
AssociationMPCPlayCDAudioOnArrivalF=Play Audio CD
AssociationMPCPlayCDAudioS=Audio CD
AssociationMPCPlayDVDMovieArrivalF=Play DVD Movie
AssociationMPCPlayDVDMovieS=DVD Movie
AssociationMPCPlayMusicFilesF=Play Music
AssociationMPCPlayMusicFilesS=Music Files
AssociationMPCPlayVideoFilesF=Play Video
AssociationMPCPlayVideoFilesS=Video Files
PinToTaskBar=Pin to TaskBar
ComponentWillBeDownloaded=will be downloaded
ComponentAlreadyDownloaded=already downloaded
