; Built by scripts/build-installer.ps1.
#ifndef AppVersion
  #error Run scripts/build-installer.ps1
#endif
; TestRoot builds a copy that installs into one folder without admin rights, for testing.
#ifdef TestRoot
  #define AppDir TestRoot + "\app"
  #define VstDir TestRoot + "\VST3"
#else
  ; The plugin looks for its worker here.
  #define AppDir "{autopf}\Plugins by Dom\StemForge"
  #define VstDir "{commoncf}\VST3"
#endif

[Setup]
#ifdef TestRoot
AppId=StemForge-installer-test
PrivilegesRequired=lowest
OutputBaseFilename=StemForge-test-setup
#else
AppId={{7B0F5A34-6C1E-4C0B-9E55-3D2A8F1C6E01}
PrivilegesRequired=admin
OutputBaseFilename=StemForge-{#AppVersion}-Setup
#endif
AppName=StemForge
AppVersion={#AppVersion}
AppPublisher=Plugins by Dom
AppPublisherURL=https://github.com/pluginsbydom/stemforge
AppSupportURL=https://github.com/pluginsbydom/stemforge/issues
AppCopyright=Copyright (c) 2026 Plugins by Dom
VersionInfoVersion={#AppVersion}
DefaultDirName={#AppDir}
DisableDirPage=yes
DisableProgramGroupPage=yes
InfoBeforeFile=LICENSING.txt
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
OutputDir=build\out
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\StemForge.exe

[InstallDelete]
Type: filesandordirs; Name: "{app}\worker"
Type: filesandordirs; Name: "{app}\licenses"
Type: filesandordirs; Name: "{#VstDir}\StemForge.vst3"

[Files]
Source: "..\build-ninja\StemForge_artefacts\Release\VST3\StemForge.vst3\*"; DestDir: "{#VstDir}\StemForge.vst3"; Flags: recursesubdirs ignoreversion
Source: "..\build-ninja\StemForge_artefacts\Release\Standalone\StemForge.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\worker\dist\stem_worker\*"; DestDir: "{app}\worker"; Flags: recursesubdirs ignoreversion
Source: "build\licenses\*"; DestDir: "{app}\licenses"; Flags: recursesubdirs ignoreversion
Source: "LICENSING.txt"; DestDir: "{app}"; Flags: ignoreversion

#ifndef TestRoot
[Icons]
Name: "{autoprograms}\StemForge"; Filename: "{app}\StemForge.exe"
#endif
