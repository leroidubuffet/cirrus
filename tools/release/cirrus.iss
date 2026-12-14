; Windows installer for Cirrus (docs/releasing.md). Built by package-windows.sh with Inno Setup 6:
;   ISCC /DVersion=<version> /DSource=<staging dir> /DOutput=<output dir> cirrus.iss
; The staging dir holds Cirrus.vst3, Cirrus.clap, Cirrus.exe and LICENSE.txt, already signed
; when a certificate is available.

#ifndef Version
  #error Pass /DVersion=<version>
#endif
#ifndef Source
  #error Pass /DSource=<staging dir>
#endif
#ifndef Output
  #define Output "."
#endif

[Setup]
; Fixed forever, like the plugin IDs (docs/plugin-ids.md): upgrades find the earlier install by it.
AppId={{68F56450-3A7A-4418-9A38-EBD774FB5AEE}
AppName=Cirrus
AppVersion={#Version}
AppVerName=Cirrus {#Version}
AppPublisher=Cirrus
AppPublisherURL=https://github.com/leroidubuffet/cirrus
AppSupportURL=https://github.com/leroidubuffet/cirrus/issues
DefaultDirName={autopf}\Cirrus
DisableProgramGroupPage=yes
DisableDirPage=yes
LicenseFile={#Source}\LICENSE.txt
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir={#Output}
OutputBaseFilename=Cirrus-{#Version}-Windows-x64
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=Cirrus {#Version}

[Types]
Name: "full"; Description: "All formats"
Name: "custom"; Description: "Choose formats"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 (Common Files\VST3)"; Types: full custom
Name: "clap"; Description: "CLAP (Common Files\CLAP)"; Types: full custom
Name: "app"; Description: "Standalone application"; Types: full

[Files]
Source: "{#Source}\Cirrus.vst3\*"; DestDir: "{commoncf64}\VST3\Cirrus.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Source}\Cirrus.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap; Flags: ignoreversion
Source: "{#Source}\Cirrus.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
Source: "{#Source}\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{autoprograms}\Cirrus"; Filename: "{app}\Cirrus.exe"; Components: app

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\Cirrus.vst3"
