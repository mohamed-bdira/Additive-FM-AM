; Inno Setup 6 script. Build with:
;   iscc /DAppVersion=1.0.0 /DBuildDir=..\..\build packaging\windows\Cortexia.iss
#ifndef AppVersion
  #error Pass /DAppVersion=x.y.z
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build"
#endif
#define Artefacts BuildDir + "\Cortexia_artefacts\Release"

[Setup]
AppId={{6B0E1D0C-5B0D-4C5E-9C39-7C0A2F6E4D11}
AppName=Cortexia
AppVersion={#AppVersion}
AppPublisher=CortexiaAudio
DefaultDirName={autopf}\Cortexia
DefaultGroupName=Cortexia
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=..\..\dist
OutputBaseFilename=Cortexia-{#AppVersion}-Windows
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\Cortexia.exe

[Types]
Name: "full"; Description: "VST3 plugin and standalone app"
Name: "custom"; Description: "Choose components"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plugin"; Types: full custom
Name: "app"; Description: "Standalone app"; Types: full custom

[Files]
Source: "{#Artefacts}\VST3\Cortexia.vst3\*"; DestDir: "{commoncf64}\VST3\Cortexia.vst3"; Components: vst3; Flags: recursesubdirs ignoreversion
Source: "{#Artefacts}\Standalone\Cortexia.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion

[Icons]
Name: "{group}\Cortexia"; Filename: "{app}\Cortexia.exe"; Components: app
