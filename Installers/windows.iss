#define N "NAM KNOB PRO X"
#define V "1.2.0"
#define A "..\build\NamKnobProX_artefacts\Release"
[Setup]
AppId={{7B0E2D8C-4E0B-4F47-9C55-6D1C2E5A9F31}
AppName={#N}
AppVersion={#V}
AppPublisher=VFXA
DefaultDirName={autopf}\VFXA\{#N}
DefaultGroupName={#N}
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=NAM-KNOB-PRO-X-Windows-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
UninstallDisplayIcon={app}\{#N}.exe
WizardStyle=modern
[Components]
Name: "vst3"; Description: "VST3 plugin (for your DAW)"; Types: full compact custom
Name: "app"; Description: "Standalone app"; Types: full custom
[Files]
Source: "{#A}\VST3\{#N}.vst3\*"; DestDir: "{commoncf64}\VST3\{#N}.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#A}\Standalone\{#N}.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
Source: "..\Documentation\UserManual.md"; DestDir: "{app}"; DestName: "User Manual.txt"; Flags: ignoreversion
[Icons]
Name: "{group}\{#N}"; Filename: "{app}\{#N}.exe"; Components: app
Name: "{autodesktop}\{#N}"; Filename: "{app}\{#N}.exe"; Components: app; Tasks: desk
[Tasks]
Name: "desk"; Description: "Desktop shortcut"; Components: app
[Run]
Filename: "{app}\{#N}.exe"; Description: "Open {#N}"; Flags: nowait postinstall skipifsilent; Components: app
