;
; (C) 2024 see Authors.txt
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
;Chinese Simplified
sc.WelcomeLabel2=这将会安装 [name] 到您的系统中。%n%n建议您关闭所有其它应用程序后再继续安装。
sc.WinVersionTooLowError=运行 [name] 需要 Windows 7 或更高版本的系统。


[CustomMessages]
; comp=component, tsk=Task, msg=Message

;Chinese Simplified
sc.langid=00002052
sc.langcode=sc
sc.comp_mpciconlib=图标库
sc.comp_mpcresources=翻译
sc.comp_mpcbeshellext=安装 shell 扩展
sc.comp_intel_msdk=H.264 MVC 3D 解码器
sc.msg_DeleteSettings=是否同时删除 MPC-3D 设置？%n%n如果您打算再次安装 MPC-3D 则无需删除。
sc.msg_NoD3DX9DLL_found=还没安装最新版本的 DirectX 运行库！%n%n无论哪个版本的操作系统，请下载及更新至最新版本的 DirectX 运行库（2010 年 6 月及以上）。
sc.msg_SetupIsRunningWarning=MPC-3D 安装程序正在运行中！
sc.msg_simd_sse2=该版本的 MPC-3D 需要支持 SSE2 指令集的处理器。%n%n但是您的处理器并不支持该指令集。
sc.tsk_AllUsers=为所有用户安装
sc.tsk_CurrentUser=仅为当前用户安装
sc.tsk_Other=其他任务:
sc.tsk_LongPathsEnable=启用 Windows 10 的长路径支持
sc.tsk_ResetSettings=重置设置
sc.types_DefaultInstallation=默认设置安装
sc.types_CustomInstallation=自定义设置安装
sc.ViewChangelog=查看更新日志
sc.AssociationFormatsAV=视频及音频文件关联设置:
sc.AssociationFormats=关联视频及音频文件
sc.AssociationVideo=关联视频文件
sc.AssociationAudio=关联音频文件
sc.AssociationPlaylist=关联播放列表文件
sc.AutoPlayType=自动播放:
sc.AssociationMPCPlayCDAudioOnArrivalF=播放音频 CD
sc.AssociationMPCPlayCDAudioS=音频 CD
sc.AssociationMPCPlayDVDMovieArrivalF=播放 DVD 电影
sc.AssociationMPCPlayDVDMovieS=DVD 电影
sc.AssociationMPCPlayMusicFilesF=播放音乐
sc.AssociationMPCPlayMusicFilesS=音乐文件
sc.AssociationMPCPlayVideoFilesF=播放视频
sc.AssociationMPCPlayVideoFilesS=视频文件
sc.PinToTaskBar=锁定到任务栏
sc.ComponentWillBeDownloaded=将会下载
sc.ComponentAlreadyDownloaded=已经下载
sc.task_info_hint=选择一个项目以查看其作用。
sc.task_longpaths_info=Windows 通常将文件的完整路径（文件夹和名称）限制为 260 个字符。此项会启用 Windows 自带的“长路径”设置，使 MPC-3D 和其他支持它的程序能打开路径更长的文件。该设置对整台电脑生效，卸载 MPC-3D 后仍保持启用。仅当路径很长的文件无法打开时才需要。
sc.task_updates_info=MPC-3D 大约每周向 GitHub 查询一次是否有新版本，并通知您。它不会自行下载或安装任何内容。您可以在“选项”的“其它”中更改此设置。
sc.task_reset_info=删除播放器已保存的设置，使其以默认设置启动。
sc.comp_info_hint=选择一个组件以查看其用途。
sc.comp_main_info=播放器本体，包含英文菜单、用于蓝光光盘和菜单的 libbluray，以及 3D 输出模式。始终安装。
sc.comp_intel_msdk_info=Intel 的 MVC 软件解码器。MVC 是 3D 蓝光光盘和 MVC 3D 文件（例如 MakeMKV 转录文件）的 3D 视频格式。没有它，这些内容只能以 2D 播放。适用于任何显卡。
sc.comp_mpcresources_info=其他语言的菜单和对话框（保加利亚语、中文、法语、德语、日语、俄语、西班牙语等）。如果使用英文版播放器则不需要。
sc.tsk_CheckUpdates=自动检查更新
