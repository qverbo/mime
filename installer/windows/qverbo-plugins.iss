; Windows installer for the qverbo plugins.
; Build:  ISCC /DVersion=0.1.10 qverbo-plugins.iss            (all plugins, MIME pre-selected)
;         ISCC /DVersion=0.1.10 /DOnlyMime qverbo-plugins.iss  (MIME only)

#ifndef Version
  #define Version "0.1.0"
#endif
#define Root "..\..\build"

[Setup]
#ifdef OnlyMime
AppName=MIME
AppId={{7B2E6C4A-1F3D-4E8A-9C21-5A6B7C8D9E01}
OutputBaseFilename=MIME-Windows-Setup
#else
AppName=qverbo Plugins
AppId={{3C9D1E2F-4A5B-4C6D-8E7F-901A2B3C4D5E}
OutputBaseFilename=qverbo-Plugins-Windows-Setup
#endif
AppVersion={#Version}
AppPublisher=qverbo
AppPublisherURL=https://github.com/qverbo/mime
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=no
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
Compression=lzma2
SolidCompression=yes
OutputDir=..\..\dist-installers
UninstallDisplayName=qverbo plugins
CloseApplications=yes

[Types]
Name: "custom"; Description: "Pick plugins"; Flags: iscustom

[Components]
Name: "mime"; Description: "MIME  (beat-reading vocal saturation)"; Types: custom
#ifndef OnlyMime
Name: "rage"; Description: "FILIPINA RAGE  (808 / kick crunch)"
Name: "hex";  Description: "HEX GATE  (vocal glitcher)"
Name: "poss"; Description: "POSSESSION  (vocal layer effects)"
Name: "dance"; Description: "DANCE CHANCE!  (kick / 808 sidechain moves for vocals)"
#endif

[Files]
Source: "{#Root}\MIME_artefacts\Release\VST3\MIME.vst3\*"; DestDir: "{commoncf64}\VST3\MIME.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion; Components: mime
#ifndef OnlyMime
Source: "{#Root}\FilipinaRage_artefacts\Release\VST3\FILIPINA RAGE.vst3\*"; DestDir: "{commoncf64}\VST3\FILIPINA RAGE.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion; Components: rage
Source: "{#Root}\HexGate_artefacts\Release\VST3\HEX GATE.vst3\*"; DestDir: "{commoncf64}\VST3\HEX GATE.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion; Components: hex
Source: "{#Root}\Possession_artefacts\Release\VST3\POSSESSION.vst3\*"; DestDir: "{commoncf64}\VST3\POSSESSION.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion; Components: poss
Source: "{#Root}\DanceChance_artefacts\Release\VST3\DANCE CHANCE!.vst3\*"; DestDir: "{commoncf64}\VST3\DANCE CHANCE!.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion; Components: dance
#endif

[InstallDelete]
; remove old single-file copies so the DAW doesn't see two versions
Type: files; Name: "{commoncf64}\VST3\MIME.vst3"; Components: mime
#ifndef OnlyMime
Type: files; Name: "{commoncf64}\VST3\FILIPINA-RAGE.vst3"; Components: rage
Type: files; Name: "{commoncf64}\VST3\HEX-GATE.vst3"; Components: hex
Type: files; Name: "{commoncf64}\VST3\POSSESSION.vst3"; Components: poss
Type: files; Name: "{commoncf64}\VST3\DANCE-CHANCE.vst3"; Components: dance
#endif

[Messages]
FinishedLabel=Installed to C:\Program Files\Common Files\VST3.%n%nFL Studio: Options > Manage plugins > Find installed plugins.%nAbleton / other DAWs: rescan VST3 plugins.
