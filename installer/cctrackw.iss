; Inno Setup script for cctrackw (Inno Setup 6.4 or later, also 7).
;
; A per-user setup: no administrator rights, installed into %LOCALAPPDATA%\Programs\cctrackw. It copies
; cctrackw.exe (the window and the tray icon), cctrackw-line.exe (the status line command of Claude Code), the
; README, the licence and the third-party notices, adds a Start menu shortcut and, as a task that can be
; unticked, a shortcut in the Startup folder that starts cctrackw in the notification area at sign-in.
; It does not change Claude Code's settings: the README says how to make cctrackw-line.exe the status line.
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
; An update closes a running cctrackw so that its file can be replaced; it is not started again by setup.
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
Source: "{#BinDir}\cctrackw.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BinDir}\cctrackw-line.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\THIRD-PARTY-NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\cctrackw"; Filename: "{app}\cctrackw.exe"
Name: "{userstartup}\cctrackw"; Filename: "{app}\cctrackw.exe"; Parameters: "--tray"; Tasks: autostart

[Run]
Filename: "{app}\cctrackw.exe"; Description: "Start cctrackw"; Flags: nowait postinstall skipifsilent

[UninstallRun]
; Asks a running cctrackw to close (it leaves its tray icon properly), so that its file can be removed.
Filename: "{sys}\taskkill.exe"; Parameters: "/IM cctrackw.exe"; Flags: runhidden; RunOnceId: "CloseCctrackw"
