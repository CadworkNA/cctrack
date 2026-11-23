; Inno Setup script for cctrackw (Inno Setup 6.4 or later, also 7).
;
; A per-user setup: no administrator rights, installed into %LOCALAPPDATA%\Programs\cctrackw. It copies
; cctrackw.exe (the window and the tray icon), cctrackw-line.exe (the status line command of Claude Code), the
; README, the licence and the third-party notices, adds a Start menu shortcut and, as a task that can be
; unticked, a shortcut in the Startup folder that starts cctrackw in the notification area at sign-in.
; It does not change Claude Code's settings: the README says how to make cctrackw-line.exe the status line.
;
; An update works while cctrackw is in use. Setup closes a running cctrackw.exe (Restart Manager) and starts it in
; the notification area again afterwards. Claude Code may start cctrackw-line.exe at any moment, and a running
; program cannot be replaced but can be renamed: both programs are moved aside before the new ones are installed
; (see MoveAside below).
;
; Build:  build.ps1 -Installer   (ISCC /DAppVersion=X.Y.Z /DBinDir=<build tree> installer\cctrackw.iss)
; Signed: ISCC /DSIGN "/Sartifactsigning=<command> $f" ...   (build.ps1 -Installer -Sign)
;
; Unattended: cctrackw-X.Y.Z-setup.exe /VERYSILENT /SUPPRESSMSGBOXES [/TASKS=""] installs without the Startup
; shortcut when /TASKS="" is given, and never starts cctrackw.

#pragma message "Compiler: Inno Setup " + DecodeVer(Ver, 3)
#if Ver < EncodeVer(6, 4, 0)
  #error Inno Setup 6.4 or later is needed.
#endif
; CI pins the compiler (scripts\ensure-inno.ps1, build.ps1 passes /DRequireInnoVersion=X.Y.Z): another one stops here.
#ifdef RequireInnoVersion
  #if DecodeVer(Ver, 3) != RequireInnoVersion
    #error The compiler is not the pinned Inno Setup version RequireInnoVersion: see the "Compiler:" line above.
  #endif
#endif
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef BinDir
  #error Define BinDir, the directory of the built executables: ISCC /DBinDir=<build tree> (build.ps1 -Installer does).
#endif
#define AppName "cctrackw"

[Setup]
AppId={{4E008725-732E-4608-8349-C1A969655A57}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Cadwork Informatique Inc.
AppPublisherURL=https://github.com/CadworkNA/cctrackw
VersionInfoVersion={#AppVersion}
VersionInfoCompany=Cadwork Informatique Inc.
VersionInfoDescription={#AppName} setup
VersionInfoProductName={#AppName}
; For the current user only: {autopf} is then %LOCALAPPDATA%\Programs, {autoprograms} the user's Start menu.
PrivilegesRequired=lowest
DefaultDirName={autopf}\cctrackw
DisableProgramGroupPage=yes
AllowUNCPath=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
SetupIconFile=..\res\cctrackw.ico
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\cctrackw.exe
; An update closes a running cctrackw; CurStepChanged below starts it again, as it does not register for a restart.
CloseApplications=yes
RestartApplications=no
OutputDir=..\build\installer
OutputBaseFilename=cctrackw-{#AppVersion}-setup
Compression=lzma2
SolidCompression=yes
#ifdef SIGN
SignTool=artifactsigning
SignedUninstaller=yes
#endif

[Tasks]
Name: "autostart"; Description: "Start cctrackw in the notification area when I sign in"

[Files]
Source: "{#BinDir}\cctrackw.exe"; DestDir: "{app}"; Flags: ignoreversion; BeforeInstall: MoveAside
Source: "{#BinDir}\cctrackw-line.exe"; DestDir: "{app}"; Flags: ignoreversion; BeforeInstall: MoveAside
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\THIRD-PARTY-NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion

[InstallDelete]
; What an earlier setup moved aside while it was running.
Type: files; Name: "{app}\*.exe.old-*"

[UninstallDelete]
Type: files; Name: "{app}\*.exe.old-*"

[Icons]
Name: "{autoprograms}\cctrackw"; Filename: "{app}\cctrackw.exe"
Name: "{userstartup}\cctrackw"; Filename: "{app}\cctrackw.exe"; Parameters: "--tray"; Tasks: autostart

[Run]
Filename: "{app}\cctrackw.exe"; Description: "Start cctrackw"; Flags: nowait postinstall skipifsilent

[UninstallRun]
; Asks a running cctrackw to close (it leaves its tray icon properly), so that its file can be removed.
Filename: "{sys}\taskkill.exe"; Parameters: "/IM cctrackw.exe"; Flags: runhidden; RunOnceId: "CloseCctrackw"

[Code]
var
  WasRunning: Boolean;

// A running program cannot be replaced or deleted, but it can be renamed. The existing program is moved aside
// under another name before the new one is installed. The one moved aside is deleted at once if it is not
// running, else by the next setup or the uninstaller ([InstallDelete], [UninstallDelete]).
procedure MoveAside();
var
  Existing, Aside: String;
begin
  Existing := ExpandConstant(CurrentFileName);
  if FileExists(Existing) then
  begin
    Aside := Existing + '.old-' + GetDateTimeString('yyyymmddhhnnss', #0, #0);
    if RenameFile(Existing, Aside) then
    begin
      Log('Moved aside: ' + Aside);
      DeleteFile(Aside);
    end;
  end;
end;

// Before setup closes it: a running cctrackw has a hidden window of this class for its tray icon.
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  WasRunning := FindWindowByClassName('cctrackw-tray') <> 0;
  Log('cctrackw was running: ' + IntToStr(Ord(WasRunning)));
  Result := '';
end;

// A cctrackw that was running is started again in the notification area. If it was not closed after all, the
// new one finds it and leaves at once.
procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
begin
  if (CurStep = ssPostInstall) and WasRunning then
  begin
    Log('Starting cctrackw in the notification area again.');
    Exec(ExpandConstant('{app}\cctrackw.exe'), '--tray', '', SW_SHOWNORMAL, ewNoWait, ResultCode);
  end;
end;
