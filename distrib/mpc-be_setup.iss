;
; (C) 2009-2025 see Authors.txt
;
; This file is part of MPC-BE and MPC-3D (a fork of MPC-BE).
;
; MPC-3D is free software; you can redistribute it and/or modify
; it under the terms of the GNU General Public License as published by
; the Free Software Foundation; either version 3 of the License, or
; (at your option) any later version.
;
; MPC-3D is distributed in the hope that it will be useful,
; but WITHOUT ANY WARRANTY; without even the implied warranty of
; MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
; GNU General Public License for more details.
;
; You should have received a copy of the GNU General Public License
; along with this program.  If not, see <http://www.gnu.org/licenses/>.

#if VER < EncodeVer(6,5,2)
  #error A more recent version of Inno Setup 6 is required to compile this script (6.5.2 or newer)
#endif
#ifndef UNICODE
  #error Use the Unicode Inno Setup
#endif

; Requirements:
; Inno Setup Unicode: http://www.jrsoftware.org/isdl.php

; MPC-3D is 64-bit only
#ifdef Win32Build
  #error MPC-3D is 64-bit only: the 32-bit build is not supported
#endif
#define localize
;#define Win32Build

; Don't forget to update the DirectX SDK number in "include\Version.h" (not updated so often)

; From now on you shouldn't need to change anything

#define ISPP_INVOKED
#include "..\include\Version.h"

#define app_name         "MPC-3D"
#define copyright_year   str(MPC_YEAR_COMMENTS)
#define app_url          str(MPC_VERSION_COMMENTS)
#if MPC_VERSION_STATUS == 1 && MPC_VERSION_REV == 0
  #define app_version    str(MPC_VERSION_MAJOR) + "." + str(MPC_VERSION_MINOR) + "." + str(MPC_VERSION_PATCH)
#else
  #define app_version    str(MPC_VERSION_MAJOR) + "." + str(MPC_VERSION_MINOR) + "." + str(MPC_VERSION_PATCH) + "." + str(MPC_VERSION_REV)
#endif  
; shown to people (file name, titles); AppVersion stays numeric
#if MPC3D_VERSION_BETA == 1
  #define app_version_text app_version + " beta"
  #define app_file_version app_version + ".beta"
#else
  #define app_version_text app_version
  #define app_file_version app_version
#endif

#define bin_dir        = "..\_bin"

#define bindir       = bin_dir + "\mpc-be_x64"
#define mpc_exe      = "mpc-3d.exe"
#define mpc_ini      = "mpc-3d.ini"
#define dxdir        = "MPC_components\DirectX\x64"
#define BeveledLabel = app_name + " " + app_version_text
#define Description  = app_name + " " + app_version_text
#define VisualElementsManifest = "VisualElements\mpc-3d.VisualElementsManifest.xml"
; Folder names the player really uses: %APPDATA%\MPC-3D, HKCU\Software\MPC-3D, HKLM\Software\MPC-3D
; (the player restores its shaders from %ProgramData%\<shader_store>\)
#define shader_store = "MPC-3D"

[Setup]
AppId={{2A27D37C-4416-4E41-8166-E5C39B6A00EF}
DefaultGroupName={#app_name}
OutputBaseFilename={#app_name}.{#app_file_version}.x64
UninstallDisplayName={#app_name} {#app_version_text}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
AppName={#app_name}
AppVerName={#app_name} {#app_version_text}
VersionInfoDescription={#app_name} Setup
VersionInfoProductName={#app_name}
AppVersion={#app_version}
AppPublisher={#app_name} (based on MPC-BE)
AppPublisherURL={#app_url}
AppSupportURL={#app_url}
AppUpdatesURL={#app_url}
AppContact={#app_url}
AppCopyright=Copyright © {#copyright_year} all contributors, see Authors.txt
VersionInfoCompany={#app_name} (based on MPC-BE)
VersionInfoCopyright=Copyright © {#copyright_year}, MPC-BE Team and {#app_name} contributors
VersionInfoProductVersion={#app_version}
VersionInfoProductTextVersion={#app_version_text}
VersionInfoTextVersion={#app_version}
VersionInfoVersion={#app_version}
UninstallDisplayIcon={app}\{#mpc_exe}
DefaultDirName={code:GetInstallFolder}
LicenseFile=..\LICENSE.txt
OutputDir=Output
SetupIconFile=..\src\apps\mplayerc\res\icon.ico
AppReadmeFile={app}\README.html
WizardImageFile=WizardImageFile.png
WizardSmallImageFile=WizardSmallImageFile.png
WizardImageFileDynamicDark=WizardImageFile.png
WizardSmallImageFileDynamicDark=WizardSmallImageFile.png
#if VER >= EncodeVer(6,6,0)
WizardStyle=modern dynamic
#endif
Compression=lzma2/ultra
InternalCompressLevel=ultra
SolidCompression=yes
AllowNoIcons=yes
; Inno Setup's own language window can open behind other windows, so the script asks for the language: AskForLanguage
ShowLanguageDialog=no
ShowTasksTreeLines=yes
DisableDirPage=auto
DisableProgramGroupPage=auto
MinVersion=6.1.7600
; no AppMutex: Setup closes the player itself and Windows opens it again as it was (CMainFrame::GetReopenParams)
CloseApplications=yes
RestartApplications=yes
ChangesAssociations=true
#ifdef Sign
SignTool=OpenSourceSign
#endif

[Languages]
Name: en; MessagesFile: compiler:Default.isl

#ifdef localize
Name: bg; MessagesFile: compiler:Languages\Bulgarian.isl
Name: br; MessagesFile: compiler:Languages\BrazilianPortuguese.isl
Name: by; MessagesFile: Languages\Belarusian.isl
Name: ca; MessagesFile: compiler:Languages\Catalan.isl
Name: cz; MessagesFile: compiler:Languages\Czech.isl
Name: de; MessagesFile: compiler:Languages\German.isl
Name: el; MessagesFile: Languages\Greek.isl
Name: es; MessagesFile: compiler:Languages\Spanish.isl
Name: eu; MessagesFile: Languages\Basque.isl
Name: fr; MessagesFile: compiler:Languages\French.isl
Name: he; MessagesFile: compiler:Languages\Hebrew.isl
Name: hr; MessagesFile: Languages\Croatian.isl
Name: hu; MessagesFile: compiler:Languages\Hungarian.isl
Name: hy; MessagesFile: compiler:Languages\Armenian.isl
Name: it; MessagesFile: compiler:Languages\Italian.isl
Name: ja; MessagesFile: compiler:Languages\Japanese.isl
Name: kr; MessagesFile: compiler:Languages\Korean.isl
Name: nl; MessagesFile: compiler:Languages\Dutch.isl
Name: pl; MessagesFile: compiler:Languages\Polish.isl
Name: ro; MessagesFile: Languages\Romanian.isl
Name: ru; MessagesFile: compiler:Languages\Russian.isl
Name: sc; MessagesFile: Languages\ChineseSimplified.isl
Name: sk; MessagesFile: compiler:Languages\Slovak.isl
Name: sl; MessagesFile: compiler:Languages\Slovenian.isl
Name: sv; MessagesFile: compiler:Languages\Swedish.isl
Name: tc; MessagesFile: Languages\ChineseTraditional.isl
Name: tr; MessagesFile: compiler:Languages\Turkish.isl
Name: ua; MessagesFile: compiler:Languages\Ukrainian.isl
#endif

; Include installer's custom messages
#include ".\CustomMessages\custom_messages.iss"
#ifdef localize
#include ".\CustomMessages\custom_messages.bg.iss"
#include ".\CustomMessages\custom_messages.br.iss"
#include ".\CustomMessages\custom_messages.by.iss"
#include ".\CustomMessages\custom_messages.ca.iss"
#include ".\CustomMessages\custom_messages.cz.iss"
#include ".\CustomMessages\custom_messages.de.iss"
#include ".\CustomMessages\custom_messages.el.iss"
#include ".\CustomMessages\custom_messages.es.iss"
#include ".\CustomMessages\custom_messages.eu.iss"
#include ".\CustomMessages\custom_messages.fr.iss"
#include ".\CustomMessages\custom_messages.he.iss"
#include ".\CustomMessages\custom_messages.hu.iss"
#include ".\CustomMessages\custom_messages.hy.iss"
#include ".\CustomMessages\custom_messages.it.iss"
#include ".\CustomMessages\custom_messages.ja.iss"
#include ".\CustomMessages\custom_messages.kr.iss"
#include ".\CustomMessages\custom_messages.nl.iss"
#include ".\CustomMessages\custom_messages.pl.iss"
#include ".\CustomMessages\custom_messages.ro.iss"
#include ".\CustomMessages\custom_messages.ru.iss"
#include ".\CustomMessages\custom_messages.sc.iss"
#include ".\CustomMessages\custom_messages.sk.iss"
#include ".\CustomMessages\custom_messages.sl.iss"
#include ".\CustomMessages\custom_messages.sv.iss"
#include ".\CustomMessages\custom_messages.tc.iss"
#include ".\CustomMessages\custom_messages.tr.iss"
#include ".\CustomMessages\custom_messages.ua.iss"
#endif

[Messages]
WelcomeLabel1=[name/ver]
BeveledLabel={#BeveledLabel}

[Types]
Name: default; Description: {cm:types_DefaultInstallation}
Name: custom;  Description: {cm:types_CustomInstallation}; Flags: iscustom

[Components]
Name: "main";          Description: "{#Description}";           Types: default custom; Flags: fixed
Name: "intel_msdk";    Description: "{cm:comp_intel_msdk}";     Types: default custom; Flags: disablenouninstallwarning;
#ifdef localize
Name: "mpcresources";  Description: "{cm:comp_mpcresources}";   Types: custom;         Flags: disablenouninstallwarning
#endif

[Tasks]
Name: desktopicon;              Description: {cm:CreateDesktopIcon};     GroupDescription: {cm:AdditionalIcons}
Name: desktopicon\user;         Description: {cm:tsk_CurrentUser};       GroupDescription: {cm:AdditionalIcons}; Flags: exclusive
Name: desktopicon\common;       Description: {cm:tsk_AllUsers};          GroupDescription: {cm:AdditionalIcons}; Flags: unchecked exclusive
Name: pintotaskbar;             Description: {cm:PinToTaskBar};          GroupDescription: {cm:AdditionalIcons}; OnlyBelowVersion: 0,6.4

Name: checkupdates;             Description: {cm:tsk_CheckUpdates};      GroupDescription: {cm:tsk_Other}
Name: longpathsenable;          Description: {cm:tsk_LongPathsEnable};   GroupDescription: {cm:tsk_Other};       Flags: checkedonce unchecked; MinVersion: 10.0.14393; Check: not LongPathIsEnabled()
;;ResetSettings
Name: reset_settings;           Description: {cm:tsk_ResetSettings};     GroupDescription: {cm:tsk_Other};       Flags: checkedonce unchecked; Check: SettingsExist()

; README.html: the player opens it at a section, also without internet
#if Exec("cmd.exe", "/c python make_readme_html.py ..\README.md " + bindir + "\README.html", SourcePath) != 0
  #error README.html could not be made from README.md (make_readme_html.py needs Python)
#endif

[Files]
Source: "{#bindir}\{#mpc_exe}";             DestDir: "{app}"; Flags: ignoreversion;                                   Components: main
Source: "{#bindir}\libbluray-4.dll";        DestDir: "{app}"; Flags: ignoreversion;                                   Components: main
Source: "{#bindir}\libbluray-j2se-1.5.2.jar";      DestDir: "{app}"; Flags: ignoreversion;                            Components: main
Source: "{#bindir}\libbluray-awt-j2se-1.5.2.jar";  DestDir: "{app}"; Flags: ignoreversion;                            Components: main
Source: "{#dxdir}\d3dcompiler_47.dll";       DestDir: "{app}"; Flags: ignoreversion;                                   Components: main;          Check: not D3DCompiler_47_DLLExists();
Source: "{#dxdir}\d3dx9_43.dll";             DestDir: "{app}"; Flags: ignoreversion;                                   Components: main;          Check: not D3DX9_43_DLLExists();
#ifdef localize
Source: "{#bindir}\Lang\mpcresources.??.dll";             DestDir: "{app}\Lang"; Flags: ignoreversion; Components: mpcresources
#endif
Source: "..\LICENSE.txt";                  DestDir: "{app}";                             Flags: ignoreversion; Components: main
Source: "{#bindir}\README.html";            DestDir: "{app}";                             Flags: ignoreversion; Components: main
Source: "..\docs\Authors.txt";             DestDir: "{app}";                             Flags: ignoreversion; Components: main
Source: "..\docs\Authors mpc-hc team.txt"; DestDir: "{app}";                             Flags: ignoreversion; Components: main
Source: "..\docs\Changelog.MPC-3D.txt";    DestDir: "{app}"; DestName: "Changelog.txt"; Flags: ignoreversion; Components: main
Source: "Shaders\*.hlsl";                  DestDir: "{commonappdata}\{#shader_store}\Shaders"; Flags: ignoreversion; Components: main;
Source: "Shaders\*.hlsl";                  DestDir: "{app}\Shaders";                     Flags: ignoreversion; Components: main; Check: IniUsed()
Source: "Shaders11\*.hlsl";                DestDir: "{commonappdata}\{#shader_store}\Shaders11"; Flags: ignoreversion; Components: main;
Source: "Shaders11\*.hlsl";                DestDir: "{app}\Shaders11";                   Flags: ignoreversion; Components: main; Check: IniUsed()
Source: "VisualElements\*.png";            DestDir: "{app}";                             Flags: ignoreversion; Components: main
Source: "{#VisualElementsManifest}";       DestDir: "{app}";                             Flags: ignoreversion; Components: main
Source: "MPC_components\IntelMediaSDK\libmfxsw64.dll"; DestDir: "{app}"; Flags: ignoreversion; Components: intel_msdk;

[Icons]
Name: {group}\{#app_name};                          Filename: {app}\{#mpc_exe};       Comment: {#app_name} {#app_version};            WorkingDir: {app}; IconFilename: {app}\{#mpc_exe}; IconIndex: 0
Name: {commondesktop}\{#app_name};                  Filename: {app}\{#mpc_exe};       Comment: {#app_name} {#app_version};            WorkingDir: {app}; IconFilename: {app}\{#mpc_exe}; IconIndex: 0; Tasks: desktopicon\common
Name: {userdesktop}\{#app_name};                    Filename: {app}\{#mpc_exe};       Comment: {#app_name} {#app_version};            WorkingDir: {app}; IconFilename: {app}\{#mpc_exe}; IconIndex: 0; Tasks: desktopicon\user
Name: {group}\{cm:UninstallProgram,{#app_name}};    Filename: {uninstallexe};          Comment: {cm:UninstallProgram,{#app_name}};     WorkingDir: {app}
Name: {group}\MPC-3D README;                          Filename: {app}\README.html;  WorkingDir: {app}
Name: {group}\Changelog;                             Filename: {app}\Changelog.txt;     Comment: {cm:ViewChangelog};                    WorkingDir: {app}
Name: {group}\{cm:ProgramOnTheWeb,{#app_name}};      Filename: {#app_url}

[Run]
; NVIDIA 3D in a borderless window needs two settings in the NVIDIA driver, for the player only (nothing happens without an NVIDIA card)
Filename: "{app}\{#mpc_exe}"; Parameters: "/nv3dprofile add"; WorkingDir: "{app}"; Flags: runhidden
; through explorer.exe, so that they never run as administrator, also when Setup started itself again (AskForLanguage)
Filename: "{win}\explorer.exe"; Parameters: """{app}\{#mpc_exe}""";   Flags: nowait postinstall skipifsilent unchecked; Description: "{cm:LaunchProgram,{#app_name}}"
Filename: "{win}\explorer.exe"; Parameters: """{app}\Changelog.txt"""; Flags: nowait postinstall skipifsilent unchecked; Description: "{cm:ViewChangelog}"

[InstallDelete]
; replaced by README.html
Type: files; Name: "{app}\README.md"
; MPC-BE's changelog, before 0.2.0
Type: files; Name: "{app}\Changelog.Rus.txt"
Type: files; Name: "{group}\ChangelogRus.lnk"
Type: files; Name: "{userdesktop}\{#app_name}.lnk";   Check: not WizardIsTaskSelected('desktopicon\user')   and SetupMadeDesktopIcon('user')
Type: files; Name: "{commondesktop}\{#app_name}.lnk"; Check: not WizardIsTaskSelected('desktopicon\common') and SetupMadeDesktopIcon('common')
Type: files; Name: "{app}\AUTHORS";                   Check: IsUpgrade()
Type: files; Name: "{app}\ChangeLog";                 Check: IsUpgrade()
Type: files; Name: "{app}\ChangeLogRus";              Check: IsUpgrade()
Type: files; Name: "{app}\COPYING";                   Check: IsUpgrade()
Type: filesandordirs; Name: "{commonappdata}\{#app_name}\Shaders"; Tasks: reset_settings
Type: filesandordirs; Name: "{commonappdata}\{#app_name}\Shaders11"; Tasks: reset_settings
#ifdef localize
; remove the old language dlls when upgrading
Type: files; Name: "{app}\mpcresources.??.dll"
#endif

[UninstallDelete]

[UninstallRun]
Filename: "{app}\{#mpc_exe}"; Parameters: "/nv3dprofile remove"; WorkingDir: "{app}"; Flags: runhidden; RunOnceId: "NV3DProfile"
;Filename: "{app}\{#mpc_exe}"; Parameters: "/unregall"; WorkingDir: "{app}"; Flags: runhidden

;[Registry]

[Registry]
Root: HKLM; Subkey: "SOFTWARE\Clients\Media\{#app_name}"; Flags: dontcreatekey uninsdeletekey
Root: HKLM; Subkey: "SOFTWARE\Microsoft\Windows\CurrentVersion\App Paths\{#mpc_exe}"; ValueType: string; ValueName: ""; ValueData: "{app}\{#mpc_exe}"; Flags: deletekey uninsdeletekey

[Code]
function IsProcessorFeaturePresent(Feature: Integer): Boolean;
external 'IsProcessorFeaturePresent@kernel32.dll stdcall';

const
  installer_mutex = 'mpc3d_setup_mutex';
  LOAD_LIBRARY_AS_DATAFILE = $2;

  SHCONTCH_NOPROGRESSBOX = 4;
  SHCONTCH_RESPONDYESTOALL = 16;

function LoadLibraryEx(lpFileName: String; hFile: THandle; dwFlags: DWORD): THandle; external 'LoadLibraryExW@kernel32.dll stdcall';
function LoadString(hInstance: THandle; uID: SmallInt; var lpBuffer: Char; nBufferMax: Integer): Integer; external 'LoadStringW@user32.dll stdcall';
function SetFileAttributes(lpFileName: String; dwFileAttributes: Cardinal): Integer; external 'SetFileAttributesW@kernel32.dll stdcall';

var
  TasksList: TNewCheckListBox;
  ReqPage: TWizardPage;
  JavaFound, Vision3DFound: Boolean;

// thank for code to "El Sanchez" from forum.oszone.net
procedure PinToTaskbar(Filename: String; IsPin: Boolean);
var
  hInst: THandle;
  buf: array [0..255] of char;
  i, Res: Integer;
  strVerb, sVBSFile: String;
  objShell, colVerbs, oFile: Variant;
begin
  if (GetWindowsVersion shr 24 < 6) or ((GetWindowsVersion shr 24 = 6) and ((GetWindowsVersion shr 16) and $FF < 1)) then Exit; // Windows 7 check
  if not FileExists(Filename) then Exit;

  Log('Start PinToTaskbar');
  if IsPin then Res := 5386 else Res := 5387;

  begin
    hInst := LoadLibraryEx(ExpandConstant('{sys}\shell32.dll'), 0, LOAD_LIBRARY_AS_DATAFILE);
    if hInst <> 0 then
    try
      for i := 0 to LoadString(hInst, Res, buf[0], 255)-1 do strVerb := strVerb + Buf[i];
      try
        objShell := CreateOleObject('Shell.Application');
      except
        ShowExceptionMessage;
        Exit;
      end;
      oFile    := objShell.Namespace(ExtractFileDir(Filename)).ParseName(ExtractFileName(Filename));
      colVerbs := oFile.Verbs;

      if IsWin64 and (Pos (ExpandConstant ('{pf64}\'), Filename) = 1) then
      begin
        sVBSFile := GenerateUniqueName (GetTempDir, 'mpc_3d.vbs');
        SaveStringToFile (sVBSFile, \
          'Set oShell=CreateObject("Shell.Application")'  + #13 + \
          'Set oVerbs=oShell.NameSpace("' + ExtractFileDir (Filename) + '").ParseName("' + ExtractFileName (Filename) + '").Verbs' + #13 + \
          'For Each oVerb In oVerbs'                      + #13 + \
          '  If (oVerb="' + strVerb + '") Then'           + #13 + \
          '    oVerb.DoIt'                                + #13 + \
          '    Exit For'                                  + #13 + \
          '  End If'                                      + #13 + \
          'Next'                                , False);

        exec( ExpandConstant ('{win}\Sysnative\cscript.exe'), '"' + sVBSFile + '" /B', '', SW_HIDE, ewWaitUntilTerminated, i);
        DeleteFile (sVBSFile);
      end else
      begin
        for i := colVerbs.Count downto 1 do if colVerbs.Item[i].Name = strVerb then
        begin
          if (IsPin and oFile.IsLink) then
            DeleteFile (ExpandConstant ('{userappdata}\Microsoft\Internet Explorer\Quick Launch\User Pinned\TaskBar\') + ExtractFileName (Filename));

          colVerbs.Item[i].DoIt;
          Break;
        end;
      end;
    finally
      FreeDLL(hInst);
    end;
  end;
  Log('PinToTaskbar done.');
end;

procedure Unzip(ZipPath, FileName, TargetPath: String); 
var
  ShellObj, ZipFile, Item, TargetFolder: Variant;
  str: String;
begin
  if FileExists(ZipPath) then
  begin
    Log('Start unziping ' + ZipPath);
    try
      ShellObj := CreateOleObject('Shell.Application');
      ZipFile := ShellObj.NameSpace(ZipPath);
      ForceDirectories(TargetPath);
      TargetFolder := ShellObj.NameSpace(TargetPath);
      if Length(FileName)>0 then
      begin
        Item := ZipFile.ParseName(FileName);
        TargetFolder.CopyHere(Item, SHCONTCH_NOPROGRESSBOX or SHCONTCH_RESPONDYESTOALL);
      end
      else
        TargetFolder.CopyHere(ZipFile.Items, SHCONTCH_NOPROGRESSBOX or SHCONTCH_RESPONDYESTOALL);
    except
      Log('ERROR: unziping failed');
      str := 'Unable to extract ' + ZipPath;
      if Length(FileName)>0 then str := str + '\' + FileName;
      MsgBox(str, mbError, MB_OK);
      Exit;
    end;
    Log('Unzip done.');
  end else
    Log('ERROR: File ' + ZipPath + ' not found');
end;

function GetInstallFolder(Default: String): String;
var
  sInstallPath: String;
begin
  Result := '';
  if RegQueryStringValue(HKLM, 'SOFTWARE\{#app_name}', 'ExePath', sInstallPath) then
  begin
    Result := ExtractFileDir(sInstallPath);
  end;

  if (Result = '') or not DirExists(Result) then
  begin
    Result := ExpandConstant('{autopf}\{#app_name}');
  end;
end;

function D3DX9_43_DLLExists(): Boolean;
begin
  if FileExists(ExpandConstant('{sys}\d3dx9_43.dll')) then
    Result := True
  else
    Result := False;
end;

function D3DCompiler_47_DLLExists(): Boolean;
begin
  if FileExists(ExpandConstant('{sys}\d3dcompiler_47.dll')) then
    Result := True
  else
    Result := False;
end;

function Is_SSE2_Supported(): Boolean;
begin
  // PF_XMMI64_INSTRUCTIONS_AVAILABLE
  Result := IsProcessorFeaturePresent(10);
end;

function IsUpgrade(): Boolean;
var
  sPrevPath: String;
begin
  sPrevPath := WizardForm.PrevAppDir;
  Result := (sPrevPath <> '');
end;

function IniUsed(): Boolean;
begin
  Result := FileExists(ExpandConstant('{app}\{#mpc_ini}'));
end;

function LongPathIsEnabled(): Boolean;
var
  Value: Cardinal ;
begin
  if not RegQueryDWordValue(HKEY_LOCAL_MACHINE, 'SYSTEM\CurrentControlSet\Control\FileSystem', 'LongPathsEnabled', Value) then
    Value := 0;

  if Value = 0 then
    Result := False // LongPathsEnabled not found or not enabled
  else
    Result := True; // is enabled
end;

// Check if settings exist
function SettingsExist(): Boolean;
begin
  if RegKeyExists(HKEY_CURRENT_USER, 'Software\{#app_name}') or
  FileExists(ExpandConstant('{app}\{#mpc_ini}')) then
    Result := True
  else
    Result := False;
end;

// ---- 3D requirements detection ----

function IsJavaHome(Home: String): Boolean;
begin
  Result := False;
  if Home = '' then Exit;
  Home := AddBackslash(Home);
  Result := FileExists(Home + 'bin\server\jvm.dll') or FileExists(Home + 'jre\bin\server\jvm.dll');
end;

// Java 8 or newer: "1.8", "1.8.0_x", "9", "11.0.2", "17" ...
function JavaVersionOk(Ver: String): Boolean;
var
  N: Integer;
begin
  if Copy(Ver, 1, 2) = '1.' then
    Delete(Ver, 1, 2);
  N := 0;
  while (Length(Ver) > 0) and (Ver[1] >= '0') and (Ver[1] <= '9') do
  begin
    N := N * 10 + (Ord(Ver[1]) - Ord('0'));
    Delete(Ver, 1, 1);
  end;
  Result := (N >= 8);
end;

// Looks at value ValueName of <RootKey>\<any subkey><Suffix> for a Java home
function AnySubkeyJava(const RootKey, Suffix, ValueName: String): Boolean;
var
  Subs: TArrayOfString;
  I: Integer;
  Home: String;
begin
  Result := False;
  if RegGetSubkeyNames(HKLM64, RootKey, Subs) then
    for I := 0 to GetArrayLength(Subs) - 1 do
      if RegQueryStringValue(HKLM64, RootKey + '\' + Subs[I] + Suffix, ValueName, Home) and IsJavaHome(Home) then
      begin
        Result := True;
        Exit;
      end;
end;

function JavaSoftJava(const Key: String): Boolean;
var
  Ver, Home: String;
begin
  Result := False;
  if RegQueryStringValue(HKLM64, 'SOFTWARE\JavaSoft\' + Key, 'CurrentVersion', Ver) and JavaVersionOk(Ver) then
    if RegQueryStringValue(HKLM64, 'SOFTWARE\JavaSoft\' + Key + '\' + Ver, 'JavaHome', Home) then
      Result := IsJavaHome(Home);
end;

function Java64Installed(): Boolean;
begin
  Result := IsJavaHome(GetEnv('JAVA_HOME'))
    or JavaSoftJava('JRE') or JavaSoftJava('Java Runtime Environment')
    or JavaSoftJava('JDK') or JavaSoftJava('Java Development Kit')
    or AnySubkeyJava('SOFTWARE\Eclipse Adoptium\JRE', '\hotspot\MSI', 'Path')
    or AnySubkeyJava('SOFTWARE\Eclipse Adoptium\JDK', '\hotspot\MSI', 'Path')
    or AnySubkeyJava('SOFTWARE\Azul Systems\Zulu', '', 'InstallationPath')
    or AnySubkeyJava('SOFTWARE\Microsoft\JDK', '\hotspot\MSI', 'Path');
end;

function Vision3DInstalled(): Boolean;
begin
  Result := FileExists(ExpandConstant('{commonpf32}') + '\NVIDIA Corporation\3D Vision\nvStereoApiI64.dll');
end;

procedure OpenUrl(const Url: String);
var
  ErrorCode: Integer;
begin
  ShellExec('open', Url, '', '', SW_SHOWNORMAL, ewNoWait, ErrorCode);
end;

procedure LinkJavaTemurinClick(Sender: TObject);
begin
  OpenUrl('https://adoptium.net/temurin/releases/?os=windows&arch=x64&package=jre');
end;

procedure LinkJavaOracleClick(Sender: TObject);
begin
  OpenUrl('https://www.java.com/en/download/manual.jsp');
end;

procedure Link3DFixClick(Sender: TObject);
begin
  OpenUrl('https://helixmod.blogspot.com/2017/05/3d-fix-manager.html');
end;

// Appends a wrapped text block at Y on the page; returns the Y below it
function AddReqText(Page: TWizardPage; const Text: String; Y: Integer; Bold: Boolean): Integer;
var
  L: TNewStaticText;
begin
  L := TNewStaticText.Create(Page);
  L.Parent := Page.Surface;
  L.WordWrap := True;
  L.AutoSize := True;
  L.Left := 0;
  L.Top := Y;
  L.Width := Page.SurfaceWidth;
  if Bold then
    L.Font.Style := [fsBold];
  L.Caption := Text;
  Result := L.Top + L.Height + ScaleY(6);
end;

function AddReqLink(Page: TWizardPage; const Text: String; Y: Integer; Handler: TNotifyEvent): Integer;
var
  L: TNewStaticText;
begin
  // TNewLinkLabel has no OnClick in Inno 6.7, so a static text styled as a link is used
  L := TNewStaticText.Create(Page);
  L.Parent := Page.Surface;
  L.Left := ScaleX(16);
  L.Top := Y;
  L.Cursor := crHand;
  L.Font.Style := [fsUnderline];
  L.Font.Color := $CC6600; // blue (BGR)
  L.Caption := Text;
  L.OnClick := Handler;
  Result := L.Top + L.Height + ScaleY(6);
end;

// Informational page; only created when Java or 3D Vision is missing
procedure CreateRequirementsPage(AfterID: Integer);
var
  Y: Integer;
begin
  JavaFound := Java64Installed();
  Vision3DFound := Vision3DInstalled();
  if JavaFound and Vision3DFound then Exit;

  ReqPage := CreateCustomPage(AfterID, '3D requirements',
    'Some optional components for full 3D and Blu-ray support were not found on this PC.');
  Y := 0;

  if JavaFound then
    Y := AddReqText(ReqPage, 'Java (for Blu-ray discs with Java menus): found.', Y, True)
  else
  begin
    Y := AddReqText(ReqPage, 'Java (for Blu-ray discs with Java menus): not found.', Y, True);
    Y := AddReqText(ReqPage, 'These discs need a 64-bit Java runtime, version 8 or newer, from any vendor ' +
      '(for example Eclipse Temurin, Oracle Java, Microsoft OpenJDK or Azul Zulu). ' +
      'Without it such discs play the main movie without their menus.', Y, False);
    Y := AddReqLink(ReqPage, 'Eclipse Temurin JRE (free, open source) - choose Windows x64', Y, @LinkJavaTemurinClick);
    Y := AddReqLink(ReqPage, 'Oracle Java (free for personal use) - choose Windows Offline (64-bit)', Y, @LinkJavaOracleClick);
  end;

  Y := Y + ScaleY(8);

  if Vision3DFound then
    Y := AddReqText(ReqPage, 'NVIDIA 3D Vision (for Frame packed 3D): found.', Y, True)
  else
  begin
    Y := AddReqText(ReqPage, 'NVIDIA 3D Vision (for Frame packed 3D): not found.', Y, True);
    Y := AddReqText(ReqPage, 'Frame packed output needs NVIDIA''s 3D Vision stereo driver. ' +
      'NVIDIA last included it in GeForce driver 425.31 (April 2019); newer drivers need the 3D Vision ' +
      'components added back, which the free tool "3D Fix Manager" does. ' +
      'Without it the TV will not switch to 3D in Frame packed mode; the side by side and top-bottom modes ' +
      'work without it, using the TV''s own 3D mode.', Y, False);
    Y := AddReqLink(ReqPage, '3D Fix Manager (helixmod blog)', Y, @Link3DFixClick);
  end;
end;

function GetCustomTask(TaskIndex: Integer): Boolean;
begin 
  Result := TasksList.Checked[TaskIndex];
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  // Hide the License page
  if IsUpgrade() and (PageID = wpLicense) then
    Result := True;
end;

// what the last installation wrote about itself
function GetInstalledValue(Name: String): String;
begin
  if not RegQueryStringValue(HKLM, ExpandConstant('Software\Microsoft\Windows\CurrentVersion\Uninstall\{#emit SetupSetting("AppId")}_is1'), Name, Result) then
    Result := '';
end;

// Which: user or common. False if the desktop icon is not from Setup: then it is the user's own.
function SetupMadeDesktopIcon(Which: String): Boolean;
begin
  Result := Pos(',desktopicon\' + Which + ',', ',' + GetInstalledValue('Inno Setup: Selected Tasks') + ',') > 0;
end;

procedure CleanUpSettingsAndFiles();
Var
  resCode: integer;
begin
  Log('Start CleanUpSettingsAndFiles');
  // Unregister all extensions, include custom
  Exec(ExpandConstant('{app}\{#mpc_exe}'), ' /unregall', ExpandConstant('{app}'), SW_HIDE, ewWaitUntilTerminated, resCode);

  DeleteFile(ExpandConstant('{app}\{#mpc_ini}'));
  DeleteFile(ExpandConstant('{app}\default.mpcpl'));
  DeleteFile(ExpandConstant('{userappdata}\{#app_name}\default.mpcpl'));
  RemoveDir(ExpandConstant('{userappdata}\{#app_name}'));
  RegDeleteKeyIncludingSubkeys(HKCU, 'Software\{#app_name}');
  RegDeleteKeyIncludingSubkeys(HKLM, 'SOFTWARE\{#app_name}');
  Log('CleanUpSettingsAndFiles done.');
end;

// "Automatically check for updates": the player keeps it in its ini file (in its own folder or in %APPDATA%) or in the registry
function UpdateIniFile(): String;
begin
  Result := AddBackslash(WizardDirValue()) + '{#mpc_ini}';
  if not FileExists(Result) then
    Result := ExpandConstant('{userappdata}\{#app_name}\{#mpc_ini}');
  if not FileExists(Result) then
    Result := '';
end;

// 0: off, 1: on, -1: not chosen yet
function GetUpdateSetting(): Integer;
var
  Value: Cardinal;
  Ini: String;
begin
  Result := -1;
  Ini := UpdateIniFile();
  if Ini <> '' then
    Result := GetIniInt('Settings\Updater', 'CheckForUpdates', -1, 0, 0, Ini)
  else if RegQueryDWordValue(HKCU, 'Software\{#app_name}\Settings\Updater', 'CheckForUpdates', Value) then
    Result := Value;
end;

procedure SetUpdateSetting(Value: Integer);
begin
  if UpdateIniFile() <> '' then
    SetIniInt('Settings\Updater', 'CheckForUpdates', Value, UpdateIniFile())
  else
    RegWriteDWordValue(HKCU, 'Software\{#app_name}\Settings\Updater', 'CheckForUpdates', Value);
  // for the other users of this PC
  RegWriteDWordValue(HKLM, 'SOFTWARE\{#app_name}', 'CheckForUpdates', Value);
end;

var
  UpdateTaskSet: Boolean;
  LanguagesSet: Boolean;

procedure CurPageChanged(CurPageID: Integer); 
var
  Checking: Integer;
  begin 
  // MPC-3D: the keyboard focus on the accept / do not accept choice, so the arrow keys switch between them (not on the licence text)
  if CurPageID = wpLicense then
  begin
    if WizardForm.LicenseAcceptedRadio.Checked then
      WizardForm.ActiveControl := WizardForm.LicenseAcceptedRadio
    else
      WizardForm.ActiveControl := WizardForm.LicenseNotAcceptedRadio;
  end;
  // another language than English was chosen: the player needs its file for that
  if (CurPageID = wpSelectComponents) and not LanguagesSet then
  begin
    LanguagesSet := True;
    if ActiveLanguage() <> 'en' then
      WizardSelectComponents('mpcresources');
  end;
  // an upgrade starts with what is set in the player now
  if (CurPageID = wpSelectTasks) and not UpdateTaskSet then
  begin
    UpdateTaskSet := True;
    Checking := GetUpdateSetting();
    if Checking = 0 then
      WizardSelectTasks('!checkupdates')
    else if Checking = 1 then
      WizardSelectTasks('checkupdates');
  end;
  if CurPageID = wpReady then 
  begin 
  if GetCustomTask(0) then 
      WizardForm.ReadyMemo.Lines.Add(ExpandConstant('      {cm:AssociationVideo}'));
	if GetCustomTask(1) then 
      WizardForm.ReadyMemo.Lines.Add(ExpandConstant('      {cm:AssociationAudio}')); 
	if GetCustomTask(2) then 
      WizardForm.ReadyMemo.Lines.Add(ExpandConstant('      {cm:AssociationPlaylist}')); 
  end; 
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  sLanguage: String;
  sRegParams: String;
  resCode: integer;
  checksum: String;
begin
  if CurStep = ssPostInstall then
  begin
    if WizardIsTaskSelected('pintotaskbar') then
      PinToTaskbar(ExpandConstant('{app}\{#mpc_exe}'), True);

    if WizardIsTaskSelected('longpathsenable') then
      RegWriteDWordValue(HKLM, 'SYSTEM\CurrentControlSet\Control\FileSystem', 'LongPathsEnabled', 1);

    if WizardIsTaskSelected('reset_settings') then
      CleanUpSettingsAndFiles();

    if WizardIsTaskSelected('checkupdates') then
      SetUpdateSetting(1)
    else
      SetUpdateSetting(0);

    sLanguage := ExpandConstant('{cm:langcode}');
    RegWriteStringValue(HKLM, 'SOFTWARE\{#app_name}', 'ExePath', ExpandConstant('{app}\{#mpc_exe}'));

    if WizardIsComponentSelected('mpcresources') and FileExists(ExpandConstant('{app}\{#mpc_ini}')) then
      SetIniString('Settings', 'Language', sLanguage, ExpandConstant('{app}\{#mpc_ini}'))
    else
      RegWriteStringValue(HKCU, 'Software\{#app_name}\Settings', 'Language', sLanguage);

    if GetCustomTask(0) or GetCustomTask(1) or GetCustomTask(2) then
    begin
      if GetCustomTask(0) then
        sRegParams := sRegParams + ' /regvid';
      if GetCustomTask(1) then 
        sRegParams := sRegParams + ' /regaud';
      if GetCustomTask(2) then
        sRegParams := sRegParams + ' /regpl';
      Exec(ExpandConstant('{app}\{#mpc_exe}'), sRegParams, ExpandConstant('{app}'), SW_HIDE, ewWaitUntilTerminated, resCode);
    end;
  end;
end;

// MPC-3D: a pin on the taskbar stays after uninstalling, the user removes it. Inno Setup unpins every shortcut it deletes, and has
// no setting for that. It cannot do so for a shortcut that is already gone, so the ones to the player are deleted here first.
procedure DeletePlayerShortcuts();
var
  Group: String;
begin
  Group := GetInstalledValue('Inno Setup: Icon Group'); // {group} does not exist in the uninstaller
  if Group <> '' then
    DeleteFile(ExpandConstant('{commonprograms}\') + Group + '\{#app_name}.lnk');
  if SetupMadeDesktopIcon('common') then
    DeleteFile(ExpandConstant('{commondesktop}\{#app_name}.lnk'));
  if SetupMadeDesktopIcon('user') then
    DeleteFile(ExpandConstant('{userdesktop}\{#app_name}.lnk'));
end;

// The player turns "Disable fullscreen optimizations" on for itself when exclusive 3D is chosen. Only that is taken back, not other
// compatibility settings the user made for it.
procedure RemoveFullscreenCompatFlag();
var
  Key, Exe, Flags: String;
begin
  Key := 'Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers';
  Exe := ExpandConstant('{app}\{#mpc_exe}');
  if RegQueryStringValue(HKCU, Key, Exe, Flags) and (StringChangeEx(Flags, 'DISABLEDXMAXIMIZEDWINDOWEDMODE', '', True) > 0) then
  begin
    StringChangeEx(Flags, '  ', ' ', True);
    Flags := Trim(Flags);
    if (Flags = '') or (Flags = '~') then
      RegDeleteValue(HKCU, Key, Exe)
    else
      RegWriteStringValue(HKCU, Key, Exe, Flags);
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if (CurUninstallStep = usUninstall) then
  begin
    DeletePlayerShortcuts();
    RemoveFullscreenCompatFlag();
  end;

  // When uninstalling, ask the user to delete settings
  if ((CurUninstallStep = usUninstall) and SettingsExist()) then
  begin
    if SuppressibleMsgBox(CustomMessage('msg_DeleteSettings'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2, IDNO) = IDYES then
    begin
      DelTree(ExpandConstant('{userappdata}\{#app_name}\Shaders\*.psh'), False, True, False);
      DelTree(ExpandConstant('{userappdata}\{#app_name}\Shaders\*.hlsl'), False, True, False);
      RemoveDir(ExpandConstant('{userappdata}\{#app_name}\Shaders'));
      DelTree(ExpandConstant('{app}\Shaders\*.psh'), False, True, False);
      DelTree(ExpandConstant('{app}\Shaders\*.hlsl'), False, True, False);
      RemoveDir(ExpandConstant('{app}\Shaders'));
      DelTree(ExpandConstant('{userappdata}\{#app_name}\Shaders11\*.hlsl'), False, True, False);
      RemoveDir(ExpandConstant('{userappdata}\{#app_name}\Shaders11'));
      DelTree(ExpandConstant('{app}\Shaders11\*.hlsl'), False, True, False);
      RemoveDir(ExpandConstant('{app}\Shaders11'));
      CleanUpSettingsAndFiles();
    end;
  end;
end;

// MPC-3D: after Windows' question about administrator rights, the first window of Setup can open behind the other windows. Being on top
// needs no permission from Windows, unlike getting the focus: the window is on top while it appears and for a moment after that.
function SetWindowPos(hWnd: HWND; hWndInsertAfter: HWND; X, Y, cx, cy: Integer; uFlags: UINT): BOOL; external 'SetWindowPos@user32.dll stdcall';
function SetForegroundWindow(hWnd: HWND): BOOL; external 'SetForegroundWindow@user32.dll stdcall';
function SetTimer(hWnd, nIDEvent, uElapse, lpTimerFunc: Longword): Longword; external 'SetTimer@user32.dll stdcall';
function KillTimer(hWnd, nIDEvent: Longword): BOOL; external 'KillTimer@user32.dll stdcall';
function ShellExecuteW(hWnd: HWND; lpOperation, lpFile, lpParameters, lpDirectory: String; nShowCmd: Integer): THandle; external 'ShellExecuteW@shell32.dll stdcall';

var
  FrontTimer: Longword;
  FrontWindow: HWND;
  LangCodes: TStringList;
  LangCombo: TNewComboBox;

procedure FrontTimerProc(Arg1, Arg2, Arg3, Arg4: Longword);
begin
  KillTimer(0, FrontTimer);
  FrontTimer := 0;
  SetWindowPos(FrontWindow, -2 {HWND_NOTOPMOST}, 0, 0, 0, 0, $13 {SWP_NOSIZE or SWP_NOMOVE or SWP_NOACTIVATE}); // stays in front of the others
  SetForegroundWindow(FrontWindow);
end;

procedure KeepInFront(Window: HWND);
begin
  if FrontTimer <> 0 then
    KillTimer(0, FrontTimer);
  FrontWindow := Window;
  SetWindowPos(Window, -1 {HWND_TOPMOST}, 0, 0, 0, 0, $13);
  FrontTimer := SetTimer(0, 0, 1000, CreateCallback(@FrontTimerProc));
end;

procedure AddLanguage(Code, Name: String);
begin
  LangCodes.Add(Code);
  LangCombo.Items.Add(Name);
  if Code = ActiveLanguage() then
    LangCombo.ItemIndex := LangCodes.Count - 1;
end;

// The same window as Inno Setup's own. A running Setup cannot change its language: for another one it starts itself again with /LANG.
// Result: False to end this Setup.
function AskForLanguage(): Boolean;
var
  Form: TSetupForm;
  Text: TNewStaticText;
  ButtonOK, ButtonCancel: TNewButton;
  Params, Code: String;
  I: Integer;
begin
  Result := True;
  if WizardSilent() then
    Exit;
  for I := 1 to ParamCount() do
    if Pos('/LANG=', Uppercase(ParamStr(I))) = 1 then
      Exit;

  Form := CreateCustomForm(300, 130, True, True); // without ScaleX/ScaleY: here the form scales itself, with them it is scaled twice
  LangCodes := TStringList.Create();
  try
    Form.Caption := SetupMessage(msgSelectLanguageTitle);

    Text := TNewStaticText.Create(Form);
    Text.Parent := Form;
    Text.SetBounds(ScaleX(12), ScaleY(12), Form.ClientWidth - ScaleX(24), ScaleY(34));
    Text.AutoSize := False;
    Text.WordWrap := True;
    Text.Caption := SetupMessage(msgSelectLanguageLabel);

    LangCombo := TNewComboBox.Create(Form);
    LangCombo.Parent := Form;
    LangCombo.Style := csDropDownList;
    LangCombo.DropDownCount := 16;
    LangCombo.SetBounds(ScaleX(12), ScaleY(52), Form.ClientWidth - ScaleX(24), ScaleY(23));
    AddLanguage('en', 'English');
    AddLanguage('bg', 'Български');
    AddLanguage('br', 'Português (Brasil)');
    AddLanguage('by', 'Беларуская');
    AddLanguage('ca', 'Català');
    AddLanguage('cz', 'Čeština');
    AddLanguage('de', 'Deutsch');
    AddLanguage('el', 'Ελληνικά');
    AddLanguage('es', 'Español');
    AddLanguage('eu', 'Euskara');
    AddLanguage('fr', 'Français');
    AddLanguage('he', 'עברית');
    AddLanguage('hr', 'Hrvatski');
    AddLanguage('hu', 'Magyar');
    AddLanguage('hy', 'Հայերեն');
    AddLanguage('it', 'Italiano');
    AddLanguage('ja', '日本語');
    AddLanguage('kr', '한국어');
    AddLanguage('nl', 'Nederlands');
    AddLanguage('pl', 'Polski');
    AddLanguage('ro', 'Română');
    AddLanguage('ru', 'Русский');
    AddLanguage('sc', '简体中文');
    AddLanguage('sk', 'Slovenčina');
    AddLanguage('sl', 'Slovenščina');
    AddLanguage('sv', 'Svenska');
    AddLanguage('tc', '繁體中文');
    AddLanguage('tr', 'Türkçe');
    AddLanguage('ua', 'Українська');
    if LangCombo.ItemIndex < 0 then
      LangCombo.ItemIndex := 0;

    ButtonCancel := TNewButton.Create(Form);
    ButtonCancel.Parent := Form;
    ButtonCancel.SetBounds(Form.ClientWidth - ScaleX(12 + 80), Form.ClientHeight - ScaleY(12 + 25), ScaleX(80), ScaleY(25));
    ButtonCancel.Caption := SetupMessage(msgButtonCancel);
    ButtonCancel.ModalResult := mrCancel;
    ButtonCancel.Cancel := True;

    ButtonOK := TNewButton.Create(Form);
    ButtonOK.Parent := Form;
    ButtonOK.SetBounds(ButtonCancel.Left - ScaleX(6 + 80), ButtonCancel.Top, ScaleX(80), ScaleY(25));
    ButtonOK.Caption := SetupMessage(msgButtonOK);
    ButtonOK.ModalResult := mrOk;
    ButtonOK.Default := True;

    Form.ActiveControl := LangCombo;
    KeepInFront(Form.Handle);
    if Form.ShowModal() <> mrOk then
    begin
      Result := False;
      Exit;
    end;

    Code := LangCodes[LangCombo.ItemIndex];
    if Code <> ActiveLanguage() then
    begin
      Params := '/LANG=' + Code;
      for I := 1 to ParamCount() do
        if (Pos('/SL5=', Uppercase(ParamStr(I))) <> 1) and (Pos('/SPAWNWND=', Uppercase(ParamStr(I))) <> 1) and (Pos('/NOTIFYWND=', Uppercase(ParamStr(I))) <> 1) then
          Params := Params + ' "' + ParamStr(I) + '"';
      // not Exec: Inno Setup does not let it start Setup itself before the installation. Up to 32 is an error: then this Setup goes on.
      Result := ShellExecuteW(0, 'open', ExpandConstant('{srcexe}'), Params, '', SW_SHOWNORMAL) <= 32;
    end;
  finally
    if FrontTimer <> 0 then
    begin
      KillTimer(0, FrontTimer);
      FrontTimer := 0;
    end;
    LangCodes.Free();
    Form.Free();
  end;
end;

function InitializeSetup(): Boolean;
begin
  // Create a mutex for the installer and if it's already running display a message and stop installation
  if CheckForMutexes(installer_mutex) and not WizardSilent() then
  begin
    SuppressibleMsgBox(CustomMessage('msg_SetupIsRunningWarning'), mbError, MB_OK, MB_OK);
    Result := False;
  end else
  begin
    Result := AskForLanguage();
    if not Result then
      Exit;
    CreateMutex(installer_mutex);

    if not Is_SSE2_Supported() then
    begin
      SuppressibleMsgBox(CustomMessage('msg_simd_sse2'), mbCriticalError, MB_OK, MB_OK);
      Result := False;
    end;
  end;
end;

function InitializeUninstall(): Boolean;
begin
  if CheckForMutexes(installer_mutex) then
  begin
    SuppressibleMsgBox(CustomMessage('msg_SetupIsRunningWarning'), mbError, MB_OK, MB_OK);
    Result := False;
  end else
  begin
    Result := True;
    // (AppMutex would do this, but for Setup too)
    while Result and CheckForMutexes('{#app_name}') do
      Result := SuppressibleMsgBox(FmtMessage(SetupMessage(msgUninstallAppRunningError), ['{#app_name}']), mbError, MB_OKCANCEL, IDCANCEL) = IDOK;
    if Result then
      CreateMutex(installer_mutex);
  end;
end;

function IsInactiveLang(Lang: String): Boolean;
begin
  if ActiveLanguage() = lang then
  begin
    Result := False;
  end else
  begin
    Result := True;
  end;
end;

// MPC-3D: a description under the components list for the highlighted component
var
  ComponentInfo: TNewStaticText;

procedure UpdateComponentInfo();
var
  Caption: String;
begin
  if WizardForm.ComponentsList.ItemIndex < 0 then
  begin
    ComponentInfo.Caption := ExpandConstant('{cm:comp_info_hint}');
    Exit;
  end;
  Caption := WizardForm.ComponentsList.ItemCaption[WizardForm.ComponentsList.ItemIndex];
  if Caption = ExpandConstant('{cm:comp_intel_msdk}') then
    ComponentInfo.Caption := ExpandConstant('{cm:comp_intel_msdk_info}')
  else if Caption = ExpandConstant('{cm:comp_mpcresources}') then
    ComponentInfo.Caption := ExpandConstant('{cm:comp_mpcresources_info}')
  else
    ComponentInfo.Caption := ExpandConstant('{cm:comp_main_info}');
end;

procedure ComponentsListClick(Sender: TObject);
begin
  UpdateComponentInfo();
end;

var
  TaskInfo: TNewStaticText;

procedure UpdateTaskInfo();
var
  Caption: String;
begin
  TaskInfo.Caption := ExpandConstant('{cm:task_info_hint}');
  if WizardForm.TasksList.ItemIndex < 0 then
    Exit;
  Caption := WizardForm.TasksList.ItemCaption[WizardForm.TasksList.ItemIndex];
  if Caption = ExpandConstant('{cm:tsk_CheckUpdates}') then
    TaskInfo.Caption := ExpandConstant('{cm:task_updates_info}')
  else if Caption = ExpandConstant('{cm:tsk_LongPathsEnable}') then
    TaskInfo.Caption := ExpandConstant('{cm:task_longpaths_info}')
  else if Caption = ExpandConstant('{cm:tsk_ResetSettings}') then
    TaskInfo.Caption := ExpandConstant('{cm:task_reset_info}');
end;

procedure TasksListClick(Sender: TObject);
begin
  UpdateTaskInfo();
end;

procedure InitializeWizard();
Var
  ListBottom : Integer;
  DeltaY : Integer;
  Idx : Integer;
  Path : String;
  CustomSelectTasksPage: TWizardPage;
begin
  if not WizardSilent() then
    KeepInFront(WizardForm.Handle);

  DeltaY := ScaleY(1);

  WizardForm.ComponentsList.Height := WizardForm.ComponentsList.Height + DeltaY;

  // MPC-3D: the list only as tall as its few items, the rest of the space for the description of the highlighted component
  ListBottom := WizardForm.ComponentsList.Top + WizardForm.ComponentsList.Height;
  WizardForm.ComponentsList.Height := ScaleY(22) * WizardForm.ComponentsList.Items.Count + ScaleY(8);
  ComponentInfo := TNewStaticText.Create(WizardForm);
  ComponentInfo.Parent := WizardForm.ComponentsList.Parent;
  ComponentInfo.Left := WizardForm.ComponentsList.Left;
  ComponentInfo.Top := WizardForm.ComponentsList.Top + WizardForm.ComponentsList.Height + ScaleY(8);
  ComponentInfo.Width := WizardForm.ComponentsList.Width;
  ComponentInfo.Height := ListBottom - ComponentInfo.Top;
  ComponentInfo.AutoSize := False;
  ComponentInfo.WordWrap := True;
  // the modern style draws the top-level check boxes partly left of the list at high display scaling: more room on the left
  WizardForm.ComponentsList.Offset := ScaleX(8);
  WizardForm.TasksList.Offset := ScaleX(8);
  WizardForm.ComponentsList.OnClick := @ComponentsListClick;
  UpdateComponentInfo();

  // MPC-3D: the same for the tasks page
  ListBottom := WizardForm.TasksList.Top + WizardForm.TasksList.Height;
  if ActiveLanguage() = 'en' then
    WizardForm.TasksList.Height := WizardForm.TasksList.Height - ScaleY(80)
  else // most translations are longer
    WizardForm.TasksList.Height := WizardForm.TasksList.Height - ScaleY(112);
  TaskInfo := TNewStaticText.Create(WizardForm);
  TaskInfo.Parent := WizardForm.TasksList.Parent;
  TaskInfo.Left := WizardForm.TasksList.Left;
  TaskInfo.Top := WizardForm.TasksList.Top + WizardForm.TasksList.Height + ScaleY(8);
  TaskInfo.Width := WizardForm.TasksList.Width;
  TaskInfo.Height := ListBottom - TaskInfo.Top;
  TaskInfo.AutoSize := False;
  TaskInfo.WordWrap := True;
  WizardForm.TasksList.OnClick := @TasksListClick;
  UpdateTaskInfo();

  //Idx := WizardForm.ComponentsList.Items.IndexOf(ExpandConstant('{cm:comp_intel_msdk}'));
  //WizardForm.ComponentsList.Checked[Idx] := False;
  //Idx := WizardForm.ComponentsList.Items.IndexOf('{#mpcvr_desc}');
  //WizardForm.ComponentsList.Checked[Idx] := False;

  CustomSelectTasksPage := CreateCustomPage(wpSelectTasks, SetupMessage(msgWizardSelectTasks), SetupMessage(msgSelectTasksDesc));
  TasksList := TNewCheckListBox.Create(WizardForm);
  TasksList.Left := WizardForm.TasksList.Left; 
  TasksList.Top := WizardForm.SelectTasksLabel.Top; 
  TasksList.Width := WizardForm.TasksList.Width; 
  TasksList.Height := ListBottom - WizardForm.SelectTasksLabel.Top; // the tasks list's bottom before it was shortened for its description
  TasksList.BorderStyle := WizardForm.TasksList.BorderStyle;
  TasksList.Color := WizardForm.TasksList.Color;
  TasksList.ShowLines := WizardForm.TasksList.ShowLines;
  TasksList.MinItemHeight := WizardForm.TasksList.MinItemHeight;
  TasksList.ParentColor := WizardForm.TasksList.ParentColor;
  TasksList.WantTabs := WizardForm.TasksList.WantTabs;
  TasksList.Parent := CustomSelectTasksPage.Surface;
  TasksList.Offset := ScaleX(8); // as for the components and tasks lists

  TasksList.AddCheckBox(ExpandConstant('{cm:AssociationVideo}'),    '', 0, False, True, False, True, nil);
  TasksList.AddCheckBox(ExpandConstant('{cm:AssociationAudio}'),    '', 0, False, True, False, True, nil);
  TasksList.AddCheckBox(ExpandConstant('{cm:AssociationPlaylist}'), '', 0, False, True, False, True, nil);

  // "3D requirements" page after the tasks pages (created only when something is missing)
  CreateRequirementsPage(CustomSelectTasksPage.ID);
end;
