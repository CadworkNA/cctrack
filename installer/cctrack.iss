; Inno Setup script for cctrack (Inno Setup 6.4 or later, also 7).
;
; A per-user setup: no administrator rights, installed into %LOCALAPPDATA%\Programs\cctrack. It copies
; cctrack.exe (the window and the tray icon), cctrack-line.exe (the status line command of Claude Code), the
; README, the licence and the third-party notices, adds a Start menu shortcut and, as tasks that can be
; unticked, a shortcut in the Startup folder that starts cctrack in the notification area at sign-in, and
; cctrack-line.exe as the status line command in Claude Code's settings.json ("cctrack-line.exe --install",
; which keeps a status line it replaces). The uninstaller removes it from there and puts that one back.
;
; An update works while cctrack is in use. Setup closes a running cctrack.exe (Restart Manager) and starts it in
; the notification area again afterwards. Claude Code may start cctrack-line.exe at any moment, and a running
; program cannot be replaced but can be renamed: both programs are moved aside before the new ones are installed
; (see MoveAside below).
;
; Build:  build.ps1 -Installer   (ISCC /DAppVersion=X.Y.Z /DBinDir=<build tree> installer\cctrack.iss)
; Signed: ISCC /DSIGN "/Sartifactsigning=<command> $f" ...   (build.ps1 -Installer -Sign)
;
; Unattended: cctrack-X.Y.Z-setup.exe /VERYSILENT /SUPPRESSMSGBOXES [/TASKS=""] installs without the Startup
; shortcut and the status line when /TASKS="" is given, and never starts cctrack.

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
#define AppName "cctrack"

[Setup]
AppId={{4E008725-732E-4608-8349-C1A969655A57}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Cadwork Informatique Inc.
AppPublisherURL=https://github.com/CadworkNA/cctrack
VersionInfoVersion={#AppVersion}
VersionInfoCompany=Cadwork Informatique Inc.
VersionInfoDescription={#AppName} setup
VersionInfoProductName={#AppName}
; For the current user only: {autopf} is then %LOCALAPPDATA%\Programs, {autoprograms} the user's Start menu.
PrivilegesRequired=lowest
DefaultDirName={autopf}\cctrack
DisableProgramGroupPage=yes
AllowUNCPath=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
SetupIconFile=..\res\cctrack.ico
UninstallDisplayName={#AppName}
UninstallDisplayIcon={app}\cctrack.exe
; An update closes a running cctrack; CurStepChanged below starts it again, as it does not register for a restart.
CloseApplications=yes
RestartApplications=no
OutputDir=..\build\installer
OutputBaseFilename=cctrack-{#AppVersion}-setup
Compression=lzma2
SolidCompression=yes
#ifdef SIGN
SignTool=artifactsigning
SignedUninstaller=yes
#endif

[Tasks]
Name: "autostart"; Description: "Start cctrack in the notification area when I sign in"
Name: "statusline"; Description: "Show the usage in Claude Code's status line (changes its settings.json)"

[Files]
Source: "{#BinDir}\cctrack.exe"; DestDir: "{app}"; Flags: ignoreversion; BeforeInstall: MoveAside
Source: "{#BinDir}\cctrack-line.exe"; DestDir: "{app}"; Flags: ignoreversion; BeforeInstall: MoveAside
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\THIRD-PARTY-NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion

[InstallDelete]
; What an earlier setup moved aside while it was running.
Type: files; Name: "{app}\*.exe.old-*"

[UninstallDelete]
Type: files; Name: "{app}\*.exe.old-*"

[Icons]
Name: "{autoprograms}\cctrack"; Filename: "{app}\cctrack.exe"
Name: "{userstartup}\cctrack"; Filename: "{app}\cctrack.exe"; Parameters: "--tray"; Tasks: autostart

[Run]
Filename: "{app}\cctrack.exe"; Description: "Start cctrack"; Flags: nowait postinstall skipifsilent

[UninstallRun]
; Asks a running cctrack to close (it leaves its tray icon properly), so that its file can be removed.
Filename: "{sys}\taskkill.exe"; Parameters: "/IM cctrack.exe"; Flags: runhidden; RunOnceId: "CloseCctrack"
; Removes cctrack-line.exe from Claude Code's settings.json if it is there, putting back the status line it replaced.
Filename: "{app}\cctrack-line.exe"; Parameters: "--uninstall"; Flags: runhidden; RunOnceId: "UnsetStatusLine"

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

// Before setup closes it: a running cctrack has a hidden window of this class for its tray icon.
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  WasRunning := FindWindowByClassName('cctrack-tray') <> 0;
  Log('cctrack was running: ' + IntToStr(Ord(WasRunning)));
  Result := '';
end;

// Makes cctrack-line.exe the status line command of Claude Code; a failure is reported, but setup goes on.
procedure SetStatusLine();
var
  ResultCode: Integer;
  Output: TExecOutput;
begin
  if not ExecAndCaptureOutput(ExpandConstant('{app}\cctrack-line.exe'), '--install', '', SW_HIDE, ewWaitUntilTerminated,
                              ResultCode, Output) or (ResultCode <> 0) then
  begin
    Log('cctrack-line --install failed: ' + IntToStr(ResultCode));
    SuppressibleMsgBox('cctrack-line.exe could not be made the status line of Claude Code:' + #13#10#13#10 +
                       StringJoin(#13#10, Output.StdErr) + #13#10#13#10 +
                       'The README says how to set it by hand.', mbError, MB_OK, IDOK);
  end;
end;

// The status line is set; a cctrack that was running is started again in the notification area. If it was not
// closed after all, the new one finds it and leaves at once.
procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
begin
  if (CurStep = ssPostInstall) and WizardIsTaskSelected('statusline') then
    SetStatusLine();
  if (CurStep = ssPostInstall) and WasRunning then
  begin
    Log('Starting cctrack in the notification area again.');
    Exec(ExpandConstant('{app}\cctrack.exe'), '--tray', '', SW_SHOWNORMAL, ewNoWait, ResultCode);
  end;
end;
