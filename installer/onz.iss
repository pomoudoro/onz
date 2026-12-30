; ONZ / CS2 — instalador Inno Setup (per-user, sem admin)
; Uso: ISCC.exe /DMyAppVersion=0.2.0 /DMyStageDir=<repo>\dist\stage installer\onz.iss
; O stage e montado por tools\package_release.ps1.

#ifndef MyAppVersion
  #define MyAppVersion "0.2.0"
#endif
#ifndef MyStageDir
  #define MyStageDir "..\dist\stage"
#endif

#define MyAppName "ONZ"
#define MyAppPublisher "ONZ"
#define MyAppURL "https://github.com/pomoudoro/onz"
#define MyAppExeName "onz-hub.exe"

[Setup]
AppId={{7B0D1E9A-3C5D-4E2F-9B6A-2F4C8D1A7E33}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}/releases
VersionInfoVersion={#MyAppVersion}.0
VersionInfoCompany={#MyAppPublisher}
VersionInfoDescription=ONZ / CS2 - hub, core e overlay
DefaultDirName={localappdata}\Programs\ONZ
DefaultGroupName=ONZ
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir=..\dist
OutputBaseFilename=ONZ-Setup-{#MyAppVersion}
SetupIconFile=..\hub\src-tauri\icons\icon.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppName} / CS2
LicenseFile=..\LICENSE
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
CloseApplications=yes
RestartApplications=no
ChangesAssociations=no
SetupLogging=yes
DisableWelcomePage=no

[Languages]
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#MyStageDir}\onz-hub.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#MyStageDir}\bin\onz-core.exe"; DestDir: "{app}\bin"; Flags: ignoreversion
Source: "{#MyStageDir}\bin\onz-panel.exe"; DestDir: "{app}\bin"; Flags: ignoreversion
Source: "{#MyStageDir}\config\default.json"; DestDir: "{app}\config"; Flags: ignoreversion
Source: "{#MyStageDir}\config\presets\*"; DestDir: "{app}\config\presets"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#MyStageDir}\offsets\builds\27459479\*"; DestDir: "{app}\offsets\builds\27459479"; Flags: ignoreversion
Source: "{#MyStageDir}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#MyStageDir}\README.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\ONZ / CS2"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Desinstalar ONZ"; Filename: "{uninstallexe}"
Name: "{autodesktop}\ONZ / CS2"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,ONZ / CS2}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: files; Name: "{app}\config\local.json"
Type: files; Name: "{app}\config\local.json.bak"
Type: filesandordirs; Name: "{app}\stats"
Type: dirifempty; Name: "{app}\config\presets"
Type: dirifempty; Name: "{app}\bin"
Type: dirifempty; Name: "{app}\offsets\builds\27459479"
Type: dirifempty; Name: "{app}\offsets\builds"
Type: dirifempty; Name: "{app}\offsets"
Type: dirifempty; Name: "{app}\config"
Type: dirifempty; Name: "{app}"
