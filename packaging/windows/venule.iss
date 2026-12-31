; The installer for Windows, made by packaging\windows\pack.ps1 with Inno
; Setup 6. It installs for the one person who runs it, so it needs no
; administrator, and it can be removed in Settings, Apps.
#ifndef Version
  #error Give the version with /DVersion=
#endif
#ifndef From
  #error Give the folder of venule.exe with /DFrom=
#endif

[Setup]
AppId={{6F3C2A51-8E0B-4C7D-9A42-0B7E5D1C9F30}
AppName=Venule
AppVersion={#Version}
AppPublisher=SSR
AppPublisherURL=https://github.com/ssraavi/venule
DefaultDirName={autopf}\Venule
DefaultGroupName=Venule
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename=venule-{#Version}-setup
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
LicenseFile={#From}\LICENSE
UninstallDisplayIcon={app}\venule.exe

[Files]
Source: "{#From}\venule.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#From}\LICENSE"; DestDir: "{app}"
Source: "{#From}\THIRD_PARTY_LICENSES"; DestDir: "{app}"

[Icons]
Name: "{autoprograms}\Venule"; Filename: "{app}\venule.exe"

[Run]
Filename: "{app}\venule.exe"; Description: "Open Venule"; \
    Flags: nowait postinstall skipifsilent
