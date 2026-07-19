;--------------------------------------------------------------------------
; Vex installer (NSIS)
;
; Compile with: makensis vex.nsi
; (from within the installer-nsis/ folder; expects vex.exe next to this
; script and ../examples/, ../README.md one level up - same layout as the
; Inno Setup version.)
;--------------------------------------------------------------------------

Unicode true

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "StrFunc.nsh"
${Using:StrFunc} StrStr
${Using:StrFunc} UnStrStr
${Using:StrFunc} StrRep

!define APP_NAME "Vex"
!define APP_VERSION "1.0.0"
!define APP_PUBLISHER "Vex Language Project"
!define APP_EXE "vex.exe"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Vex"
!define ENV_HKLM_KEY "SYSTEM\CurrentControlSet\Control\Session Manager\Environment"

Name "${APP_NAME}"
OutFile "output\VexSetup-${APP_VERSION}.exe"
InstallDir "$PROGRAMFILES64\Vex"
InstallDirRegKey HKLM "Software\Vex" "InstallDir"
RequestExecutionLevel highest
SetCompressor /SOLID lzma

Var IsAdmin

;--------------------------------------------------------------------------
; UI
;--------------------------------------------------------------------------
!define MUI_ABORTWARNING

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES

!define MUI_FINISHPAGE_RUN "$SYSDIR\cmd.exe"
!define MUI_FINISHPAGE_RUN_PARAMETERS '/K $\"$INSTDIR\${APP_EXE}$\" --version'
!define MUI_FINISHPAGE_RUN_TEXT "Open a command prompt and run vex --version to verify the install"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

;--------------------------------------------------------------------------
; Elevation detection - mirrors "IsAdminInstallMode" from the Inno Setup
; version: admin installs go to Program Files + HKLM, non-admin installs
; fall back to a per-user folder + HKCU.
;--------------------------------------------------------------------------
Function .onInit
  UserInfo::GetAccountType
  Pop $0
  ${If} $0 == "Admin"
    StrCpy $IsAdmin "1"
  ${Else}
    StrCpy $IsAdmin "0"
    StrCpy $INSTDIR "$LOCALAPPDATA\Programs\Vex"
  ${EndIf}
FunctionEnd

Function un.onInit
  UserInfo::GetAccountType
  Pop $0
  ${If} $0 == "Admin"
    StrCpy $IsAdmin "1"
  ${Else}
    StrCpy $IsAdmin "0"
  ${EndIf}
FunctionEnd

;--------------------------------------------------------------------------
; PATH: add
;--------------------------------------------------------------------------
Function AddToPath
  ${If} $IsAdmin == "1"
    ReadRegStr $1 HKLM "${ENV_HKLM_KEY}" "Path"
  ${Else}
    ReadRegStr $1 HKCU "Environment" "Path"
  ${EndIf}

  StrCpy $2 ";$1;"
  StrCpy $3 ";$INSTDIR;"
  ${StrStr} $4 "$2" "$3"
  ${If} $4 != ""
    Goto AddToPath_done
  ${EndIf}

  StrCpy $5 "$1"
  StrLen $6 "$5"
  ${If} $6 > 0
    StrCpy $7 "$5" 1 -1
    ${If} $7 != ";"
      StrCpy $5 "$5;"
    ${EndIf}
  ${EndIf}
  StrCpy $5 "$5$INSTDIR"

  ${If} $IsAdmin == "1"
    WriteRegExpandStr HKLM "${ENV_HKLM_KEY}" "Path" "$5"
  ${Else}
    WriteRegExpandStr HKCU "Environment" "Path" "$5"
  ${EndIf}
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment" /TIMEOUT=5000

  AddToPath_done:
FunctionEnd

;--------------------------------------------------------------------------
; PATH: remove (uninstaller). Same delimiter-padding technique as the Inno
; Setup version's RemoveFromPath: pad with ';' on both ends, locate the
; padded needle, splice it out while keeping one shared ';' as separator,
; then trim the outer padding back off.
;--------------------------------------------------------------------------
Function un.RemoveFromPath
  ${If} $IsAdmin == "1"
    ReadRegStr $1 HKLM "${ENV_HKLM_KEY}" "Path"
  ${Else}
    ReadRegStr $1 HKCU "Environment" "Path"
  ${EndIf}

  StrCpy $2 ";$1;"
  StrCpy $3 ";$INSTDIR;"
  StrLen $9 "$3"

  ${UnStrStr} $4 "$2" "$3"
  ${If} $4 == ""
    Goto RemoveFromPath_done
  ${EndIf}

  StrLen $6 "$2"
  StrLen $7 "$4"
  IntOp $8 $6 - $7

  StrCpy $R0 "$2" $8 0
  IntOp $R1 $8 + $9
  IntOp $R1 $R1 - 1
  StrCpy $R2 "$2" "" $R1
  StrCpy $R3 "$R0$R2"

  StrLen $R4 "$R3"
  IntOp $R4 $R4 - 2
  StrCpy $R5 "$R3" $R4 1

  ${If} $IsAdmin == "1"
    WriteRegExpandStr HKLM "${ENV_HKLM_KEY}" "Path" "$R5"
  ${Else}
    WriteRegExpandStr HKCU "Environment" "Path" "$R5"
  ${EndIf}
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment" /TIMEOUT=5000

  RemoveFromPath_done:
FunctionEnd

;--------------------------------------------------------------------------
; File associations: build a real .reg file with the actual install path
; substituted in, then `reg.exe import` it - same approach (and the same
; per-user HKCU\Software\Classes fallback) as the Inno Setup version.
;--------------------------------------------------------------------------
Function ApplyFileAssociations
  ${If} $IsAdmin == "1"
    StrCpy $R7 "HKEY_CLASSES_ROOT"
  ${Else}
    StrCpy $R7 "HKEY_CURRENT_USER\Software\Classes"
  ${EndIf}

  ${StrRep} $R6 "$INSTDIR" "\" "\\"

  GetTempFileName $R8

  FileOpen $9 "$R8" w
  FileWrite $9 "Windows Registry Editor Version 5.00$\r$\n$\r$\n"

  FileWrite $9 "[$R7\.vex]$\r$\n"
  FileWrite $9 '@="Vex.ScriptFile"$\r$\n$\r$\n'

  FileWrite $9 "[$R7\Vex.ScriptFile]$\r$\n"
  FileWrite $9 '@="Vex Script"$\r$\n$\r$\n'

  FileWrite $9 "[$R7\Vex.ScriptFile\DefaultIcon]$\r$\n"
  FileWrite $9 '@="$R6\\vex.exe,0"$\r$\n$\r$\n'

  FileWrite $9 "[$R7\Vex.ScriptFile\shell\open\command]$\r$\n"
  FileWrite $9 '@="\"$R6\\vex.exe\" \"%1\""$\r$\n$\r$\n'

  FileWrite $9 "[$R7\.vh]$\r$\n"
  FileWrite $9 '@="Vex.HeaderFile"$\r$\n$\r$\n'

  FileWrite $9 "[$R7\Vex.HeaderFile]$\r$\n"
  FileWrite $9 '@="Vex Header File"$\r$\n$\r$\n'

  FileWrite $9 "[$R7\Vex.HeaderFile\DefaultIcon]$\r$\n"
  FileWrite $9 '@="$R6\\vex.exe,0"$\r$\n$\r$\n'

  ; Headers are meant to be imported (import "file.vh";), not run directly,
  ; so double-clicking one opens it in Notepad instead of executing it.
  FileWrite $9 "[$R7\Vex.HeaderFile\shell\open\command]$\r$\n"
  FileWrite $9 '@="notepad.exe \"%1\""$\r$\n$\r$\n'

  FileClose $9

  nsExec::ExecToLog 'reg.exe import "$R8"'
  Pop $0

  Delete "$R8"

  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment" /TIMEOUT=5000
FunctionEnd

Function un.RemoveFileAssociations
  ${If} $IsAdmin == "1"
    DeleteRegKey HKCR ".vex"
    DeleteRegKey HKCR ".vh"
    DeleteRegKey HKCR "Vex.ScriptFile"
    DeleteRegKey HKCR "Vex.HeaderFile"
  ${Else}
    DeleteRegKey HKCU "Software\Classes\.vex"
    DeleteRegKey HKCU "Software\Classes\.vh"
    DeleteRegKey HKCU "Software\Classes\Vex.ScriptFile"
    DeleteRegKey HKCU "Software\Classes\Vex.HeaderFile"
  ${EndIf}
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment" /TIMEOUT=5000
FunctionEnd

;--------------------------------------------------------------------------
; Sections (each shows as a checkbox on the Components page)
;--------------------------------------------------------------------------
Section "Vex Interpreter (required)" SecMain
  SectionIn RO
  SetOutPath "$INSTDIR"
  File "vex.exe"

  SetOutPath "$INSTDIR\examples"
  File "..\examples\*.vex"
  File "..\examples\*.vh"

  SetOutPath "$INSTDIR"
  File "..\README.md"

  WriteRegStr HKLM "Software\Vex" "InstallDir" "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "${APP_PUBLISHER}"
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
SectionEnd

Section "Add Vex to the system PATH" SecPath
  Call AddToPath
SectionEnd

Section "Associate .vex and .vh files with Vex" SecAssoc
  Call ApplyFileAssociations
SectionEnd

;--------------------------------------------------------------------------
; Uninstaller
;--------------------------------------------------------------------------
Section "Uninstall"
  Call un.RemoveFromPath
  Call un.RemoveFileAssociations

  RMDir /r "$INSTDIR"

  DeleteRegKey HKLM "${UNINST_KEY}"
  DeleteRegKey HKLM "Software\Vex"
SectionEnd
