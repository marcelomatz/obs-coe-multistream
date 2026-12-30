; Inno Setup Script — Instalador 1-Clique Windows para COE Streamers Multistream Plugin
#define MyAppName "COE Streamers Multistream Plugin (OBS)"
#define MyAppVersion "1.1.0"
#define MyAppPublisher "COE Family • COE Streamers"
#define MyAppURL "https://coestreamers.com"

[Setup]
AppId={{8F5E3B4A-9D1C-4E7A-9B3E-2C71E0C1D9A1}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
DefaultDirName={code:GetObsDir}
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

[Languages]
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "..\dist\obs-coe-multistream.dll"; DestDir: "{app}\obs-plugins\64bit"; Flags: ignoreversion

[Code]
function GetObsDir(Param: String): String;
var
  ObsPath: String;
begin
  if RegQueryStringValue(HKLM, 'SOFTWARE\OBS Studio', '', ObsPath) and DirExists(ObsPath) then
    Result := ObsPath
  else
    Result := ExpandConstant('{autopf}\obs-studio');
end;
