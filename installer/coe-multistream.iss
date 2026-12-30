; Inno Setup Script — Instalador 1-Clique Windows (Padrão Moderno OBS Studio 33+)
; Instala em: C:\ProgramData\obs-studio\plugins\obs-coe-multistream\obs-coe-multistream.dll
; Conforme https://obsproject.com/kb/legacy-plugin-locations (sem aviso "Legacy" no OBS 33+)
#define MyAppName "COE Streamers Multistream Plugin (OBS)"
#define MyAppVersion "1.3.1"
#define MyAppPublisher "COE Family • COE Streamers"
#define MyAppURL "https://github.com/marcelomatz/obs-coe-multistream"

[Setup]
AppId={{8F5E3B4A-9D1C-4E7A-9B3E-2C71E0C1D9A1}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
DefaultDirName={commonappdata}\obs-studio\plugins\obs-coe-multistream
UsePreviousAppDir=no
DisableDirPage=yes
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=COE-Multistream-Setup-v{#MyAppVersion}
Compression=lzma2
SolidCompression=yes
PrivilegesRequired=admin
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
CloseApplications=force
CloseApplicationsFilter=obs64.exe
RestartApplications=yes

[Languages]
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
; Estrutura unificada oficial do OBS Studio 33+:
; C:\ProgramData\obs-studio\plugins\obs-coe-multistream\obs-coe-multistream.dll
; C:\ProgramData\obs-studio\plugins\obs-coe-multistream\data\locale\*.ini
Source: "..\dist\obs-coe-multistream.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\data\locale\*"; DestDir: "{app}\data\locale"; Flags: ignoreversion recursesubdirs createallsubdirs

[InstallDelete]
; Remove eventuais instalações antigas em caminhos legados para evitar duplicidade e aviso "Legacy"
Type: files; Name: "{autopf}\obs-studio\obs-coe-multistream.dll"
Type: files; Name: "{autopf}\obs-studio\obs-plugins\64bit\obs-coe-multistream.dll"
Type: files; Name: "{commonappdata}\obs-studio\plugins\obs-coe-multistream\bin\64bit\obs-coe-multistream.dll"
Type: dirifempty; Name: "{commonappdata}\obs-studio\plugins\obs-coe-multistream\bin\64bit"
Type: dirifempty; Name: "{commonappdata}\obs-studio\plugins\obs-coe-multistream\bin"
