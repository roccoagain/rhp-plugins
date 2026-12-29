; The Windows installer, made with Inno Setup. .github/workflows/windows.yml builds it:
;   iscc /DVersion=1.0.0 /DBuilt=<folder with every plugin's .vst3> Installer\windows.iss
; AppId never changes: Windows uses it to find the version to replace.
#ifndef Version
  #define Version "dev"
#endif
#ifndef Built
  #define Built "..\build\vst3"
#endif
#define Vst3 "{commoncf64}\VST3"

[Setup]
AppId={{B0B5D5C6-6C1E-4B0E-9B57-2E6B0E0D7A31}
AppName=Right Half-Plane plugins
AppVersion={#Version}
AppPublisher=Right Half-Plane
AppPublisherURL=https://github.com/roccoagain/rhp-plugins
DefaultDirName={autopf}\Right Half-Plane
DisableDirPage=yes
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
WizardStyle=modern
OutputDir=..\build
OutputBaseFilename=RHP-Plugins-Windows-{#Version}
UninstallDisplayName=Right Half-Plane plugins

[Types]
Name: all; Description: "All plugins"
Name: custom; Description: "Choose plugins"; Flags: iscustom

[Components]
Name: damper; Description: "Damper"; Types: all
Name: clutch; Description: "Clutch"; Types: all
Name: bellows; Description: "Bellows"; Types: all
Name: telemetry; Description: "Telemetry"; Types: all

; A .vst3 is a folder. The old one goes first, so nothing from it is left behind.
[InstallDelete]
Type: filesandordirs; Name: "{#Vst3}\Damper.vst3"; Components: damper
Type: filesandordirs; Name: "{#Vst3}\Clutch.vst3"; Components: clutch
Type: filesandordirs; Name: "{#Vst3}\Bellows.vst3"; Components: bellows
Type: filesandordirs; Name: "{#Vst3}\Telemetry.vst3"; Components: telemetry

[Files]
Source: "{#Built}\Damper.vst3\*"; DestDir: "{#Vst3}\Damper.vst3"; Components: damper; Flags: recursesubdirs ignoreversion
Source: "{#Built}\Clutch.vst3\*"; DestDir: "{#Vst3}\Clutch.vst3"; Components: clutch; Flags: recursesubdirs ignoreversion
Source: "{#Built}\Bellows.vst3\*"; DestDir: "{#Vst3}\Bellows.vst3"; Components: bellows; Flags: recursesubdirs ignoreversion
Source: "{#Built}\Telemetry.vst3\*"; DestDir: "{#Vst3}\Telemetry.vst3"; Components: telemetry; Flags: recursesubdirs ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "License.txt"; Flags: ignoreversion
Source: "..\Common\UI\Fonts\OFL.txt"; DestDir: "{app}"; DestName: "Font license.txt"; Flags: ignoreversion
