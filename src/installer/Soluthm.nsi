; SoluthmSetup. Built by tools/Package.ps1 -Installer (makensis /INPUTCHARSET UTF8), which defines
; VERSION, VERSION4, PACKAGE (the package folder), HELPER (SoluthmMaintenance.exe), ICON, OUTFILE.
;
; NSIS owns the pages, the shortcuts, the uninstall entry and the uninstaller. Files are not written
; into the install folder by this script: the package is unpacked to $PLUGINSDIR and
; SoluthmMaintenance.exe puts it in place (all or nothing, listed in install-manifest.txt) and removes
; exactly the listed files again. NSIS itself cannot undo a half finished copy.
;
; "/S /D=<folder>" installs or updates without any page; the automatic update uses it.

Unicode true
!include MUI2.nsh
!include LogicLib.nsh
!include Sections.nsh

!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Soluthm"
!define HELPER_NAME "SoluthmMaintenance.exe"

Name "Soluthm"
OutFile "${OUTFILE}"
RequestExecutionLevel user
SetCompressor /SOLID lzma
InstallDir "$LOCALAPPDATA\Programs\Soluthm"
InstallDirRegKey HKCU "${UNINSTALL_KEY}" "InstallLocation"
ManifestDPIAware true
BrandingText "Soluthm ${VERSION}"

VIProductVersion "${VERSION4}"
VIAddVersionKey /LANG=1042 "CompanyName" "Soluthm"
VIAddVersionKey /LANG=1042 "ProductName" "Soluthm"
VIAddVersionKey /LANG=1042 "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=1042 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=1042 "FileDescription" "Soluthm Setup"
VIAddVersionKey /LANG=1042 "LegalCopyright" "Soluthm"

Var Upgrade   ; 1 when the folder already held an installation
Var UserData  ; 1 when the uninstaller is to delete settings and records

!define MUI_ICON "${ICON}"
!define MUI_UNICON "${ICON}"
!define MUI_ABORTWARNING

!define MUI_WELCOMEPAGE_TEXT "Soluthm ${VERSION}을 설치합니다. 관리자 권한은 필요 없습니다.$\r$\n$\r$\n파일을 설치한 다음 곡 폴더, 스킨, 키를 정하는 창이 열립니다.$\r$\n$\r$\n이미 설치되어 있으면 업데이트·복구합니다. 계속하기 전에 게임을 종료하세요."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE LeaveDirectory
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\Soluthm.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Soluthm 실행"
!insertmacro MUI_PAGE_FINISH

!define MUI_PAGE_CUSTOMFUNCTION_LEAVE un.LeaveComponents
!insertmacro MUI_UNPAGE_COMPONENTS
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "Korean"

; ---- install -------------------------------------------------------------------------------------
Section "Soluthm" SecProgram
  SectionIn RO
  StrCpy $Upgrade 0
  ${If} ${FileExists} "$INSTDIR\install-manifest.txt"
    StrCpy $Upgrade 1
  ${EndIf}

  InitPluginsDir
  SetOutPath "$PLUGINSDIR\package"
  File /r "${PACKAGE}\*.*"
  SetOutPath "$PLUGINSDIR"
  File "/oname=${HELPER_NAME}" "${HELPER}"

  StrCpy $0 "-1"
  ClearErrors
  ExecWait '"$PLUGINSDIR\${HELPER_NAME}" --install --source "$PLUGINSDIR\package" --dir "$INSTDIR"' $0
  ${If} $0 != 0
    SetErrorLevel 2
    Abort "설치하지 못했습니다."
  ${EndIf}

  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  ; A silent run does not take the uninstall entry away from an installation somewhere else.
  ReadRegStr $1 HKCU "${UNINSTALL_KEY}" "InstallLocation"
  ${If} ${Silent}
  ${AndIf} $1 != ""
  ${AndIf} $1 != "$INSTDIR"
    Return
  ${EndIf}
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "Soluthm"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "Soluthm"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\Soluthm.exe"
  WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  SectionGetSize ${SecProgram} $2
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "EstimatedSize" $2
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
SectionEnd

; A silent update leaves shortcuts alone, so one the user deleted does not come back.
Section "시작 메뉴 바로가기" SecStartMenu
  ${If} ${Silent}
  ${AndIf} $Upgrade == 1
    Return
  ${EndIf}
  SetOutPath "$INSTDIR"
  CreateDirectory "$SMPROGRAMS\Soluthm"
  CreateShortcut "$SMPROGRAMS\Soluthm\Soluthm.lnk" "$INSTDIR\Soluthm.exe"
  CreateShortcut "$SMPROGRAMS\Soluthm\Soluthm 런처.lnk" "$INSTDIR\SoluthmLauncher.exe"
  CreateShortcut "$SMPROGRAMS\Soluthm\Soluthm 설정·관리.lnk" "$INSTDIR\${HELPER_NAME}"
  CreateShortcut "$SMPROGRAMS\Soluthm\Soluthm 제거.lnk" "$INSTDIR\Uninstall.exe"
SectionEnd

Section "바탕 화면 바로가기" SecDesktop
  ${If} ${Silent}
  ${AndIf} $Upgrade == 1
    Return
  ${EndIf}
  SetOutPath "$INSTDIR"
  CreateShortcut "$DESKTOP\Soluthm.lnk" "$INSTDIR\Soluthm.exe"
SectionEnd

Section "-Setup"
  ${IfNot} ${Silent}
    DetailPrint "곡 폴더·스킨·키 설정 창에서 설정을 마치면 설치가 끝납니다."
    ExecWait '"$INSTDIR\${HELPER_NAME}" --setup'
  ${EndIf}
  SetOutPath "$INSTDIR" ; the working folder of the program started from the last page
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecProgram} "게임, 런처, 스킨 에디터와 기본 스킨입니다."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecStartMenu} "게임, 런처, 설정·관리, 제거 바로가기를 시작 메뉴에 만듭니다."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "바탕 화면에 게임 바로가기를 만듭니다."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Function LeaveDirectory
  ; A drive root cannot be passed in quotes, and is never installed into directly anyway.
  StrCpy $0 $INSTDIR 1 -1
  ${If} $0 == "\"
    StrCpy $INSTDIR $INSTDIR -1
    StrCpy $INSTDIR "$INSTDIR\Soluthm"
  ${EndIf}

  InitPluginsDir
  File "/oname=$PLUGINSDIR\${HELPER_NAME}" "${HELPER}"
check:
  StrCpy $0 "-1"
  ClearErrors
  ExecWait '"$PLUGINSDIR\${HELPER_NAME}" --check-folder --dir "$INSTDIR"' $0
  ${If} $0 == 1
    MessageBox MB_OK|MB_ICONEXCLAMATION "게임이 설치 폴더에 파일을 쓰므로 Program Files나 Windows 폴더에는 설치할 수 없습니다."
    Abort
  ${ElseIf} $0 == 2
    MessageBox MB_YESNO|MB_ICONQUESTION "선택한 폴더에 다른 파일이 있어 하위 폴더에 설치합니다.$\r$\n$INSTDIR\Soluthm$\r$\n계속할까요?" IDYES +2
    Abort
    StrCpy $INSTDIR "$INSTDIR\Soluthm"
    Goto check
  ${ElseIf} $0 == 3
    MessageBox MB_YESNO|MB_ICONQUESTION "이 폴더에 압축을 풀어 쓰던 Soluthm이 있습니다. 프로그램 파일을 덮어쓸까요?$\r$\n곡과 스킨은 그대로 둡니다." IDYES +2
    Abort
  ${ElseIf} $0 == 4
    MessageBox MB_OK|MB_ICONEXCLAMATION "게임이 실행 중입니다. 게임을 종료한 뒤 계속하세요."
    Abort
  ${ElseIf} $0 != 0
    MessageBox MB_OK|MB_ICONEXCLAMATION "설치 폴더를 확인하지 못했습니다."
    Abort
  ${EndIf}

  ReadRegStr $1 HKCU "${UNINSTALL_KEY}" "InstallLocation"
  ${If} $1 != ""
  ${AndIf} $1 != "$INSTDIR"
  ${AndIf} ${FileExists} "$1\install-manifest.txt"
    MessageBox MB_YESNO|MB_ICONQUESTION "기존 설치는 그대로 남고, 제거 항목과 바로가기는 새 위치를 가리킵니다.$\r$\n$1$\r$\n계속할까요?" IDYES +2
    Abort
  ${EndIf}
FunctionEnd

; ---- uninstall -----------------------------------------------------------------------------------
Section "un.Soluthm 프로그램" UnProgram
  SectionIn RO
  ; A copy outside the folder, so it can remove the installed one.
  InitPluginsDir
  File "/oname=$PLUGINSDIR\${HELPER_NAME}" "${HELPER}"
  StrCpy $0 "-1"
  ClearErrors
  ExecWait '"$PLUGINSDIR\${HELPER_NAME}" --remove --dir "$INSTDIR" --user-data $UserData' $0
  ${If} $0 != 0
    SetErrorLevel 2
    Abort "삭제하지 못했습니다."
  ${EndIf}

  ; Shortcuts and the entry belong to the installation the registry points at.
  ReadRegStr $1 HKCU "${UNINSTALL_KEY}" "InstallLocation"
  ${If} $1 == "$INSTDIR"
    Delete "$SMPROGRAMS\Soluthm\Soluthm.lnk"
    Delete "$SMPROGRAMS\Soluthm\Soluthm 런처.lnk"
    Delete "$SMPROGRAMS\Soluthm\Soluthm 설정·관리.lnk"
    Delete "$SMPROGRAMS\Soluthm\Soluthm 제거.lnk"
    RMDir "$SMPROGRAMS\Soluthm"
    Delete "$DESKTOP\Soluthm.lnk"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
  ${EndIf}

  Delete "$INSTDIR\Uninstall.exe"
  SetOutPath "$TEMP"
  RMDir "$INSTDIR" ; only when empty: the user's songs and skins keep it
SectionEnd

Section /o "un.설정과 플레이 기록 (%APPDATA%\BmsPlayer)" UnData
SectionEnd

!insertmacro MUI_UNFUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${UnProgram} "설치한 파일과 바로가기를 지웁니다. 직접 넣은 곡(Songs)과 가져온 스킨(Theme)은 남깁니다."
  !insertmacro MUI_DESCRIPTION_TEXT ${UnData} "설정, 플레이 기록, 즐겨찾기를 모두 지웁니다. 되돌릴 수 없습니다."
!insertmacro MUI_UNFUNCTION_DESCRIPTION_END

Function un.onInit
  StrCpy $UserData 0
FunctionEnd

Function un.LeaveComponents
  StrCpy $UserData 0
  ${If} ${SectionIsSelected} ${UnData}
    MessageBox MB_YESNO|MB_ICONEXCLAMATION|MB_DEFBUTTON2 "설정, 플레이 기록, 즐겨찾기를 모두 지웁니다. 되돌릴 수 없습니다.$\r$\n$APPDATA\BmsPlayer$\r$\n계속할까요?" IDYES +2
    Abort
    StrCpy $UserData 1
  ${EndIf}
FunctionEnd
