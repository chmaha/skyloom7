; Skyloom 7 Windows installer (Inno Setup 6)
; Copyright (C) 2026 chmaha, GPL-3.0-or-later

#ifndef Version
  #define Version "1.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\.."
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build"
#endif
#define Art BuildDir + "\Skyloom7_artefacts\Release"

[Setup]
AppId={{5B8E7C41-7A2D-4C1B-9E37-5A3F0C2D7E17}
AppName=Skyloom 7
AppVersion={#Version}
AppPublisher=chmaha
AppPublisherURL=https://github.com/chmaha/skyloom7
DefaultDirName={commonpf64}\Skyloom 7
DisableDirPage=yes
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
LicenseFile={#SourceDir}\LICENSE
OutputDir={#BuildDir}\installer
OutputBaseFilename=Skyloom7-{#Version}-windows-x64
Compression=lzma2/max
SolidCompression=no
UninstallDisplayName=Skyloom 7

[Types]
Name: "full"; Description: "VST3 and CLAP"
Name: "custom"; Description: "Choose formats"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plug-in"; Types: full custom
Name: "clap"; Description: "CLAP plug-in"; Types: full custom
Name: "data"; Description: "Impulse responses (required)"; Types: full custom; Flags: fixed

[Files]
Source: "{#Art}\VST3\Skyloom 7.vst3\*"; DestDir: "{commoncf64}\VST3\Skyloom 7.vst3"; Components: vst3; Flags: recursesubdirs ignoreversion
Source: "{#Art}\CLAP\Skyloom 7.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap; Flags: ignoreversion
Source: "{#BuildDir}\Skyloom7.irpack"; DestDir: "{commonappdata}\Skyloom 7"; Components: data; Flags: ignoreversion nocompression
Source: "{#SourceDir}\LICENSE"; DestDir: "{commonappdata}\Skyloom 7"; DestName: "LICENSE.txt"; Components: data
Source: "{#SourceDir}\THIRD_PARTY_NOTICES.md"; DestDir: "{commonappdata}\Skyloom 7"; Components: data
Source: "{#SourceDir}\resources\ir\README"; DestDir: "{commonappdata}\Skyloom 7"; DestName: "Samplicity README.txt"; Components: data
Source: "{#SourceDir}\docs\Skyloom 7 Manual.pdf"; DestDir: "{commonappdata}\Skyloom 7"; Components: data; Flags: skipifsourcedoesntexist
