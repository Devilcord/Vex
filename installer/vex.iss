; Inno Setup script for the Vex programming language CLI.
; Compile this with the Inno Setup Compiler (ISCC.exe) on Windows:
;   ISCC vex.iss
; Requires Inno Setup 6+ (https://jrsoftware.org/isinfo.php)

#define MyAppName "Vex"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "Vex Language Project"
#define MyAppExeName "vex.exe"

[Setup]
AppId={{B9E2F7A0-6C3D-4E1A-9B2D-6B6E2C6D5A11}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
; Installs per-machine by default so PATH changes apply system-wide;
; falls back to per-user if the installer isn't run elevated.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir=output
OutputBaseFilename=VexSetup-{#MyAppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\{#MyAppExeName}

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "addtopath"; Description: "Add Vex to the system PATH (lets you run '{#MyAppExeName}' from any terminal)"; Flags: checkedonce
Name: "fileassoc"; Description: "Associate .vex (Vex Script) and .vh (Vex Header File) with Vex"; Flags: checkedonce

[Files]
; Build vex.exe first (see ..\Makefile or cross-compile with MinGW), then
; place it next to this .iss file (or update the source path below).
Source: "vex.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\examples\*.vex"; DestDir: "{app}\examples"; Flags: ignoreversion
Source: "..\examples\*.vh"; DestDir: "{app}\examples"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion isreadme
; File-association template: the [Code] section patches a copy of this with
; the real install path and imports it via reg.exe during setup. It's also
; left in {app} as a reference / for manual re-association.
Source: "vex_file_associations.reg"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppName} Examples"; Filename: "{app}\examples"
Name: "{group}\Uninstall {#MyAppName}"; Filename: "{uninstallexe}"

[Code]
const
  EnvironmentKeyHKLM = 'SYSTEM\CurrentControlSet\Control\Session Manager\Environment';
  EnvironmentKeyHKCU = 'Environment';

function GetEnvRootKey(): Integer;
begin
  if IsAdminInstallMode then
    Result := HKEY_LOCAL_MACHINE
  else
    Result := HKEY_CURRENT_USER;
end;

function GetEnvSubKey(): String;
begin
  if IsAdminInstallMode then
    Result := EnvironmentKeyHKLM
  else
    Result := EnvironmentKeyHKCU;
end;

function NeedsAddPath(NewPath: String): Boolean;
var
  OrigPath: String;
begin
  if not RegQueryStringValue(GetEnvRootKey(), GetEnvSubKey(), 'Path', OrigPath) then
  begin
    Result := True;
    exit;
  end;
  Result := Pos(';' + Uppercase(NewPath) + ';', ';' + Uppercase(OrigPath) + ';') = 0;
end;

procedure AddToPath(NewPath: String);
var
  OrigPath: String;
begin
  if not NeedsAddPath(NewPath) then exit;

  if not RegQueryStringValue(GetEnvRootKey(), GetEnvSubKey(), 'Path', OrigPath) then
    OrigPath := '';

  if (OrigPath <> '') and (OrigPath[Length(OrigPath)] <> ';') then
    OrigPath := OrigPath + ';';

  RegWriteExpandStringValue(GetEnvRootKey(), GetEnvSubKey(), 'Path', OrigPath + NewPath);
end;

procedure RemoveFromPath(RemovePath: String);
var
  OrigPath, Padded, PaddedUpper, NeedleUpper: String;
  P, NeedleLen: Integer;
begin
  if not RegQueryStringValue(GetEnvRootKey(), GetEnvSubKey(), 'Path', OrigPath) then exit;

  Padded := ';' + OrigPath + ';';
  PaddedUpper := Uppercase(Padded);
  NeedleUpper := ';' + Uppercase(RemovePath) + ';';
  NeedleLen := Length(NeedleUpper);

  P := Pos(NeedleUpper, PaddedUpper);
  if P > 0 then
  begin
    // remove the matched entry but keep the semicolon it shared with
    // whatever comes next, so surrounding entries stay separated
    Delete(Padded, P, NeedleLen - 1);
    if (Length(Padded) > 0) and (Padded[1] = ';') then Delete(Padded, 1, 1);
    if (Length(Padded) > 0) and (Padded[Length(Padded)] = ';') then Delete(Padded, Length(Padded), 1);
    RegWriteExpandStringValue(GetEnvRootKey(), GetEnvSubKey(), 'Path', Padded);
  end;
end;

function GetClassesRootKey(): Integer;
begin
  if IsAdminInstallMode then
    Result := HKEY_CLASSES_ROOT
  else
    Result := HKEY_CURRENT_USER;
end;

function GetClassesSubKeyPrefix(): String;
begin
  if IsAdminInstallMode then
    Result := ''
  else
    Result := 'Software\Classes\';
end;

procedure SHChangeNotify(wEventId: Integer; uFlags: Integer; dwItem1: Integer; dwItem2: Integer);
external 'SHChangeNotify@shell32.dll stdcall';

const
  SHCNE_ASSOCCHANGED = $08000000;
  SHCNF_IDLIST = $0000;

// Reads vex_file_associations.reg (already installed to {app}), substitutes
// the real install path for the INSTALL_PATH placeholder, redirects
// HKEY_CLASSES_ROOT to HKEY_CURRENT_USER\Software\Classes for a per-user
// install, writes the patched .reg to a temp file, and imports it with
// reg.exe. This is the actual .reg file driving the file associations.
procedure ApplyFileAssociations();
var
  RegContentAnsi: AnsiString;
  RegContent, EscapedPath, PatchedRegFile: String;
  ResultCode: Integer;
begin
  if not LoadStringFromFile(ExpandConstant('{app}\vex_file_associations.reg'), RegContentAnsi) then
  begin
    Log('Could not read vex_file_associations.reg; skipping file associations.');
    exit;
  end;

  // LoadStringFromFile/SaveStringToFile work with AnsiString, but
  // StringChangeEx works with String - convert explicitly between the two
  // rather than mixing types on the same variable.
  RegContent := String(RegContentAnsi);

  EscapedPath := ExpandConstant('{app}');
  StringChangeEx(EscapedPath, '\', '\\', True);
  StringChangeEx(RegContent, 'INSTALL_PATH', EscapedPath, True);

  if not IsAdminInstallMode then
    StringChangeEx(RegContent, 'HKEY_CLASSES_ROOT', 'HKEY_CURRENT_USER\Software\Classes', True);

  PatchedRegFile := ExpandConstant('{tmp}\vex_assoc_patched.reg');
  SaveStringToFile(PatchedRegFile, AnsiString(RegContent), False);

  Exec(ExpandConstant('{sys}\reg.exe'), 'import "' + PatchedRegFile + '"', '',
    SW_HIDE, ewWaitUntilTerminated, ResultCode);

  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, 0, 0);
end;

procedure RemoveFileAssociations();
var
  Prefix: String;
  Root: Integer;
begin
  Root := GetClassesRootKey();
  Prefix := GetClassesSubKeyPrefix();
  RegDeleteKeyIncludingSubkeys(Root, Prefix + '.vex');
  RegDeleteKeyIncludingSubkeys(Root, Prefix + '.vh');
  RegDeleteKeyIncludingSubkeys(Root, Prefix + 'Vex.ScriptFile');
  RegDeleteKeyIncludingSubkeys(Root, Prefix + 'Vex.HeaderFile');
  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, 0, 0);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    if WizardIsTaskSelected('addtopath') then
      AddToPath(ExpandConstant('{app}'));
    if WizardIsTaskSelected('fileassoc') then
      ApplyFileAssociations();
  end;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
  begin
    RemoveFromPath(ExpandConstant('{app}'));
    RemoveFileAssociations();
  end;
end;

[Run]
Filename: "{cmd}"; Parameters: "/C ""{app}\{#MyAppExeName}"" --version"; Description: "Verify installation"; Flags: postinstall skipifsilent runhidden shellexec

[UninstallDelete]
Type: filesandordirs; Name: "{app}"
