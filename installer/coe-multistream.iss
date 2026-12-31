; Inno Setup Script — Instalador 1-Clique Windows (Padrão Moderno OBS Studio 33+)
; Instala em: C:\ProgramData\obs-studio\plugins\obs-coe-multistream\obs-coe-multistream.dll
; Conforme https://obsproject.com/kb/legacy-plugin-locations (sem aviso "Legacy" no OBS 33+)
#define MyAppName "COE Studio & Multistream Plugin (OBS)"
#define MyAppVersion "1.4.1"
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
; NOTA IMPORTANTE: Não definir CloseApplicationsFilter=obs64.exe (esse filtro filtra arquivos instalados *.dll, não processos!).
; O fechamento seguro do obs64.exe, liberação do lock na DLL e reabertura no diretório correto são gerenciados em [Code].
CloseApplications=no
RestartApplications=no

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

[Code]
var
  ObsWasRunning: Boolean;
  ObsExePath: String;

function ResolveObsExePath(): String;
var
  InstallDir: String;
  Candidate: String;
begin
  Result := '';
  if RegQueryStringValue(HKLM, 'SOFTWARE\OBS Studio', '', InstallDir) and (InstallDir <> '') then
  begin
    Candidate := AddBackslash(InstallDir) + 'bin\64bit\obs64.exe';
    if FileExists(Candidate) then
    begin
      Result := Candidate;
      Exit;
    end;
  end;

  Candidate := ExpandConstant('{autopf}\obs-studio\bin\64bit\obs64.exe');
  if FileExists(Candidate) then
  begin
    Result := Candidate;
    Exit;
  end;
end;

function IsObsProcessRunning(): Boolean;
var
  ResultCode: Integer;
begin
  Result :=
    Exec(ExpandConstant('{cmd}'),
         '/C "tasklist /FI ""IMAGENAME eq obs64.exe"" /NH | find /I ""obs64.exe"" >nul"',
         '', SW_HIDE, ewWaitUntilTerminated, ResultCode) and (ResultCode = 0);
end;

function IsTargetDllUnlocked(const TargetDll: String): Boolean;
begin
  if not FileExists(TargetDll) then
  begin
    Result := True;
    Exit;
  end;
  Result := DeleteFile(TargetDll);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  TargetDll: String;
  ResultCode: Integer;
  Attempt: Integer;
begin
  Result := '';
  ObsExePath := ResolveObsExePath();
  ObsWasRunning := IsObsProcessRunning();
  TargetDll := ExpandConstant('{app}\obs-coe-multistream.dll');

  if ObsWasRunning or (FileExists(TargetDll) and (not IsTargetDllUnlocked(TargetDll))) then
  begin
    ObsWasRunning := True;

    // 1. Solicita fechamento gracioso do OBS Studio (salva cenas e perfil normalmente)
    Exec(ExpandConstant('{sys}\taskkill.exe'), '/IM obs64.exe', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

    for Attempt := 1 to 10 do
    begin
      if (not IsObsProcessRunning()) and IsTargetDllUnlocked(TargetDll) then
        Exit;
      Sleep(400);
    end;

    // 2. Caso o OBS ainda esteja segurando a DLL após 4s, força encerramento para evitar DeleteFile código 5
    Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /IM obs64.exe /T', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

    for Attempt := 1 to 15 do
    begin
      if IsTargetDllUnlocked(TargetDll) then
        Exit;
      Sleep(400);
    end;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
  Launched: Boolean;
  WorkDir: String;
begin
  if (CurStep = ssPostInstall) and ObsWasRunning and (ObsExePath <> '') and FileExists(ObsExePath) then
  begin
    WorkDir := ExtractFileDir(ObsExePath);
    Launched := False;
    try
      Launched := ExecAsOriginalUser(ObsExePath, '', WorkDir, SW_SHOWNORMAL, ewNoWait, ResultCode);
    except
      Launched := False;
    end;

    if not Launched then
    begin
      Exec(ObsExePath, '', WorkDir, SW_SHOWNORMAL, ewNoWait, ResultCode);
    end;
  end;
end;
