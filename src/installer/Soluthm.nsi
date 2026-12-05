; SoluthmSetup. Built by tools/Package.ps1 -Installer (makensis /INPUTCHARSET UTF8), which defines
; VERSION, VERSION4, PACKAGE (the package folder), HELPER (SoluthmMaintenance.exe), ICON, OUTFILE.
;
; NSIS owns every page, the shortcuts, the uninstall entry and the uninstaller. What needs the game's
; own code is done by SoluthmMaintenance.exe with no window:
;  - files are not written into the install folder by this script. The package is unpacked to
;    $PLUGINSDIR and the helper puts it in place (all or nothing, listed in install-manifest.txt) and
;    later removes exactly the listed files. NSIS itself cannot undo a half finished copy.
;  - the settings are written in the game's formats. The pages pass their answers in a UTF-16LE file,
;    because a command line holding several song folders would be cut at ${NSIS_MAX_STRLEN} characters.
;
; "/S /D=<folder>" installs or updates without any page and leaves the settings alone; the automatic
; update uses it.

Unicode true
!include MUI2.nsh
!include LogicLib.nsh
!include Sections.nsh
!include nsDialogs.nsh
!include TextFunc.nsh
!include WinMessages.nsh

!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Soluthm"
!define HELPER_NAME "SoluthmMaintenance.exe"
!ifndef LB_SETHORIZONTALEXTENT
  !define LB_SETHORIZONTALEXTENT 0x0194
!endif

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

Var Upgrade        ; 1 when the folder already held an installation
Var UserData       ; 1 when the uninstaller is to delete settings and records

; the setup pages
Var SettingsRead   ; 1 once the saved settings were read into the values below
Var SettingsExist  ; 0 on a first installation: there is nothing to keep
Var SongsChanged   ; 1 when the user added or removed a folder
Var SkinMode       ; keep | lr2 | soluthm | theme
Var ThemePath
Var UpdateMode     ; auto | manual
Var SongList
Var RadioKeep
Var RadioLr2
Var RadioSoluthm
Var RadioTheme
Var ThemeText
Var RadioAuto
Var RadioManual

!define MUI_ICON "${ICON}"
!define MUI_UNICON "${ICON}"
!define MUI_ABORTWARNING

!define MUI_WELCOMEPAGE_TEXT "Soluthm ${VERSION}을 설치합니다. 관리자 권한은 필요 없습니다.$\r$\n$\r$\n곡 폴더, 스킨, 업데이트 방식을 고르면 설치와 함께 설정합니다. 키는 게임의 키 설정 화면에서 바꿀 수 있습니다.$\r$\n$\r$\n이미 설치되어 있으면 업데이트·복구합니다. 계속하기 전에 게임을 종료하세요."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE LeaveDirectory
!insertmacro MUI_PAGE_DIRECTORY
Page custom SongsPage SaveSongs
Page custom SkinPage LeaveSkinPage
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\Soluthm.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Soluthm 실행"
!insertmacro MUI_PAGE_FINISH

!define MUI_PAGE_CUSTOMFUNCTION_LEAVE un.LeaveComponents
!insertmacro MUI_UNPAGE_COMPONENTS
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "Korean"

; Shows what the helper wrote for the user, if anything. A silent run shows nothing.
!macro ShowHelperMessage UN
Function ${UN}ShowHelperMessage
  ${If} ${FileExists} "$PLUGINSDIR\message.txt"
    StrCpy $R0 ""
    FileOpen $R1 "$PLUGINSDIR\message.txt" r
    ${Do}
      ClearErrors
      FileReadUTF16LE $R1 $R2
      ${If} ${Errors}
        ${ExitDo}
      ${EndIf}
      StrCpy $R0 "$R0$R2"
    ${Loop}
    FileClose $R1
    Delete "$PLUGINSDIR\message.txt"
    MessageBox MB_OK|MB_ICONEXCLAMATION "$R0" /SD IDOK
  ${EndIf}
FunctionEnd
!macroend
!insertmacro ShowHelperMessage ""
!insertmacro ShowHelperMessage "un."

Function ExtractHelper
  InitPluginsDir
  File "/oname=$PLUGINSDIR\${HELPER_NAME}" "${HELPER}"
FunctionEnd

; ---- directory page -------------------------------------------------------------------------------
Function LeaveDirectory
  ; A drive root cannot be passed in quotes, and is never installed into directly anyway.
  StrCpy $0 $INSTDIR 1 -1
  ${If} $0 == "\"
    StrCpy $INSTDIR $INSTDIR -1
    StrCpy $INSTDIR "$INSTDIR\Soluthm"
  ${EndIf}

  Call ExtractHelper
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

; ---- the saved settings the pages start from ------------------------------------------------------
; Once only, so going back and forth keeps what the user changed. songs.txt holds the list.
Function ReadCurrent
  ${If} $SettingsRead == 1
    Return
  ${EndIf}
  StrCpy $SettingsRead 1
  StrCpy $SettingsExist 0
  StrCpy $SongsChanged 0
  StrCpy $UpdateMode "auto"
  StrCpy $ThemePath ""

  Call ExtractHelper
  StrCpy $0 "-1"
  ClearErrors
  ExecWait '"$PLUGINSDIR\${HELPER_NAME}" --read-settings --dir "$INSTDIR" --out "$PLUGINSDIR\current.txt"' $0
  FileOpen $9 "$PLUGINSDIR\songs.txt" w
  ${If} $0 == 0
    FileOpen $8 "$PLUGINSDIR\current.txt" r
    ${Do}
      ClearErrors
      FileReadUTF16LE $8 $1
      ${If} ${Errors}
        ${ExitDo}
      ${EndIf}
      ${TrimNewLines} "$1" $1
      StrCpy $2 $1 5
      ${If} $2 == "song="
        StrCpy $3 $1 "" 5
        FileWriteUTF16LE $9 "$3$\r$\n"
      ${ElseIf} $1 == "exists=1"
        StrCpy $SettingsExist 1
      ${ElseIf} $1 == "update=manual"
        StrCpy $UpdateMode "manual"
      ${EndIf}
    ${Loop}
    FileClose $8
  ${Else}
    StrCpy $SettingsExist 1 ; unreadable: leave the skin as it is rather than replace it
  ${EndIf}
  FileClose $9

  ${If} $SettingsExist == 1
    StrCpy $SkinMode "keep"
  ${Else}
    StrCpy $SkinMode "lr2"
  ${EndIf}
FunctionEnd

; ---- song folders page ----------------------------------------------------------------------------
Function SongsPage
  Call ReadCurrent
  !insertmacro MUI_HEADER_TEXT "곡 폴더" "BMS 곡이 들어 있는 폴더를 등록합니다."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}

  ${NSD_CreateLabel} 0 0 100% 18u "파일을 복사하지 않으며, 곡 목록은 게임이 처음 시작할 때 만듭니다. 비워 두고 나중에 게임에서 추가해도 됩니다."
  Pop $0
  ${NSD_CreateListBox} 0 21u 100% 96u ""
  Pop $SongList
  ${NSD_AddStyle} $SongList ${WS_HSCROLL}
  SendMessage $SongList ${LB_SETHORIZONTALEXTENT} 2000 0
  ${NSD_CreateButton} 0 121u 70u 15u "폴더 추가..."
  Pop $0
  ${NSD_OnClick} $0 AddSong
  ${NSD_CreateButton} 74u 121u 70u 15u "목록에서 제거"
  Pop $0
  ${NSD_OnClick} $0 RemoveSong

  FileOpen $9 "$PLUGINSDIR\songs.txt" r
  ${Do}
    ClearErrors
    FileReadUTF16LE $9 $1
    ${If} ${Errors}
      ${ExitDo}
    ${EndIf}
    ${TrimNewLines} "$1" $1
    ${If} $1 != ""
      ${NSD_LB_AddString} $SongList "$1"
    ${EndIf}
  ${Loop}
  FileClose $9

  GetFunctionAddress $0 SaveSongs
  nsDialogs::OnBack $0
  nsDialogs::Show
FunctionEnd

Function AddSong
  Pop $0
  nsDialogs::SelectFolderDialog "BMS 곡 폴더 선택" ""
  Pop $0
  ${If} $0 != error
    ${NSD_LB_FindStringExact} $SongList "$0" $1
    ${If} $1 == -1
      ${NSD_LB_AddString} $SongList "$0"
      StrCpy $SongsChanged 1
    ${EndIf}
  ${EndIf}
FunctionEnd

Function RemoveSong
  Pop $0
  ${NSD_LB_GetSelectionIndex} $SongList $0
  ${If} $0 != -1
    ${NSD_LB_DelItem} $SongList $0
    StrCpy $SongsChanged 1
  ${EndIf}
FunctionEnd

Function SaveSongs
  ${NSD_LB_GetCount} $SongList $0
  FileOpen $9 "$PLUGINSDIR\songs.txt" w
  StrCpy $1 0
  ${While} $1 < $0
    ${NSD_LB_GetItemText} $SongList $1 $2
    FileWriteUTF16LE $9 "$2$\r$\n"
    IntOp $1 $1 + 1
  ${EndWhile}
  FileClose $9
FunctionEnd

; ---- skin and update page -------------------------------------------------------------------------
Function SkinPage
  Call ReadCurrent
  !insertmacro MUI_HEADER_TEXT "스킨과 업데이트" "게임에 적용할 스킨과 업데이트 방식을 고릅니다."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}

  ${NSD_CreateFirstRadioButton} 0 0 100% 11u "현재 설정 유지"
  Pop $RadioKeep
  ${NSD_CreateAdditionalRadioButton} 0 11u 100% 11u "기본 LR2 스킨 (7키 플레이 화면)"
  Pop $RadioLr2
  ${NSD_CreateAdditionalRadioButton} 0 22u 100% 11u "Soluthm 기본 스킨"
  Pop $RadioSoluthm
  ${NSD_CreateAdditionalRadioButton} 0 33u 100% 11u "가지고 있는 LR2 스킨 폴더 가져오기"
  Pop $RadioTheme
  ${NSD_CreateText} 12u 45u 230u 13u "$ThemePath"
  Pop $ThemeText
  ${NSD_CreateButton} 246u 44u 54u 15u "찾아보기..."
  Pop $0
  ${NSD_OnClick} $0 BrowseTheme
  ${NSD_CreateLabel} 12u 60u -12u 17u "설치 위치의 Theme 폴더로 복사합니다. 테마에 없는 화면은 기본 스킨이 그립니다."
  Pop $0

  ${NSD_CreateLabel} 0 82u 100% 10u "업데이트"
  Pop $0
  ${NSD_CreateFirstRadioButton} 0 93u 100% 11u "자동 (게임·런처를 시작할 때 확인하고 묻지 않고 설치)"
  Pop $RadioAuto
  ${NSD_CreateAdditionalRadioButton} 0 104u 100% 11u "수동 (런처에서 직접 확인)"
  Pop $RadioManual
  ${NSD_CreateLabel} 0 118u 100% 18u "새 버전은 GitHub(melon1q/Soluthm)에서 받고 SHA-256을 확인합니다. 설치 파일에 코드 서명은 없습니다."
  Pop $0

  ${If} $SettingsExist != 1
    EnableWindow $RadioKeep 0
  ${EndIf}
  ${If} $SkinMode == "keep"
    ${NSD_Check} $RadioKeep
  ${ElseIf} $SkinMode == "lr2"
    ${NSD_Check} $RadioLr2
  ${ElseIf} $SkinMode == "soluthm"
    ${NSD_Check} $RadioSoluthm
  ${Else}
    ${NSD_Check} $RadioTheme
  ${EndIf}
  ${If} $UpdateMode == "manual"
    ${NSD_Check} $RadioManual
  ${Else}
    ${NSD_Check} $RadioAuto
  ${EndIf}

  GetFunctionAddress $0 SaveSkin
  nsDialogs::OnBack $0
  nsDialogs::Show
FunctionEnd

Function BrowseTheme
  Pop $0
  nsDialogs::SelectFolderDialog "LR2 스킨 폴더 선택" "$ThemePath"
  Pop $0
  ${If} $0 != error
    ${NSD_SetText} $ThemeText "$0"
    ${NSD_Uncheck} $RadioKeep
    ${NSD_Uncheck} $RadioLr2
    ${NSD_Uncheck} $RadioSoluthm
    ${NSD_Check} $RadioTheme
  ${EndIf}
FunctionEnd

Function SaveSkin
  StrCpy $SkinMode "keep"
  ${NSD_GetState} $RadioLr2 $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $SkinMode "lr2"
  ${EndIf}
  ${NSD_GetState} $RadioSoluthm $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $SkinMode "soluthm"
  ${EndIf}
  ${NSD_GetState} $RadioTheme $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $SkinMode "theme"
  ${EndIf}
  ${NSD_GetText} $ThemeText $ThemePath
  StrCpy $UpdateMode "auto"
  ${NSD_GetState} $RadioManual $0
  ${If} $0 == ${BST_CHECKED}
    StrCpy $UpdateMode "manual"
  ${EndIf}
FunctionEnd

Function LeaveSkinPage
  Call SaveSkin
  ${If} $SkinMode == "theme"
    StrCpy $0 $ThemePath 1 -1
    StrCpy $1 "-1"
    ${If} $0 != "\" ; a whole drive is not a skin folder, and cannot be passed in quotes
      ClearErrors
      ExecWait '"$PLUGINSDIR\${HELPER_NAME}" --check-theme --source "$ThemePath"' $1
    ${EndIf}
    ${If} $1 != 0
      MessageBox MB_OK|MB_ICONEXCLAMATION "LR2 스킨 파일(.lr2skin)이 있는 폴더를 고르세요."
      Abort
    ${EndIf}
  ${EndIf}
FunctionEnd

; The pages' answers, in the form readChoices (InstallerCore.h) reads.
Function WriteChoices
  FileOpen $9 "$PLUGINSDIR\choices.txt" w
  FileWriteUTF16LE $9 "skin=$SkinMode$\r$\n"
  ${If} $SkinMode == "theme"
    FileWriteUTF16LE $9 "theme=$ThemePath$\r$\n"
  ${EndIf}
  FileWriteUTF16LE $9 "update=$UpdateMode$\r$\n"
  ${If} $SongsChanged == 1
    FileWriteUTF16LE $9 "songs=changed$\r$\n"
    FileOpen $8 "$PLUGINSDIR\songs.txt" r
    ${Do}
      ClearErrors
      FileReadUTF16LE $8 $1
      ${If} ${Errors}
        ${ExitDo}
      ${EndIf}
      ${TrimNewLines} "$1" $1
      ${If} $1 != ""
        FileWriteUTF16LE $9 "song=$1$\r$\n"
      ${EndIf}
    ${Loop}
    FileClose $8
  ${EndIf}
  FileClose $9
FunctionEnd

; ---- install -------------------------------------------------------------------------------------
Section "Soluthm" SecProgram
  SectionIn RO
  StrCpy $Upgrade 0
  ${If} ${FileExists} "$INSTDIR\install-manifest.txt"
    StrCpy $Upgrade 1
  ${EndIf}

  Call ExtractHelper
  SetOutPath "$PLUGINSDIR\package"
  File /r "${PACKAGE}\*.*"
  SetOutPath "$PLUGINSDIR"

  StrCpy $0 "-1"
  ClearErrors
  ExecWait '"$PLUGINSDIR\${HELPER_NAME}" --install --source "$PLUGINSDIR\package" --dir "$INSTDIR" --message "$PLUGINSDIR\message.txt"' $0
  ${If} $0 != 0
    Call ShowHelperMessage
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

; After the files, which the theme import and the skin paths need. A problem here is reported and the
; installation stays.
Section "-Settings"
  ${IfNot} ${Silent}
    DetailPrint "곡 폴더·스킨·업데이트 설정을 저장하는 중..."
    Call WriteChoices
    StrCpy $0 "-1"
    ClearErrors
    ExecWait '"$PLUGINSDIR\${HELPER_NAME}" --apply-settings --dir "$INSTDIR" --choices "$PLUGINSDIR\choices.txt" --message "$PLUGINSDIR\message.txt"' $0
    ${If} ${FileExists} "$PLUGINSDIR\message.txt"
      Call ShowHelperMessage
    ${ElseIf} $0 != 0
      MessageBox MB_OK|MB_ICONEXCLAMATION "설정을 저장하지 못했습니다. 게임에서 설정하세요."
    ${EndIf}
  ${EndIf}
  SetOutPath "$INSTDIR" ; the working folder of the program started from the last page
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecProgram} "게임, 런처, 스킨 에디터와 기본 스킨입니다."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecStartMenu} "게임, 런처, 제거 바로가기를 시작 메뉴에 만듭니다."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "바탕 화면에 게임 바로가기를 만듭니다."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

; ---- uninstall -----------------------------------------------------------------------------------
Section "un.Soluthm 프로그램" UnProgram
  SectionIn RO
  ; A copy outside the folder, so it can remove the installed one.
  InitPluginsDir
  File "/oname=$PLUGINSDIR\${HELPER_NAME}" "${HELPER}"
  StrCpy $0 "-1"
  ClearErrors
  ExecWait '"$PLUGINSDIR\${HELPER_NAME}" --remove --dir "$INSTDIR" --user-data $UserData --message "$PLUGINSDIR\message.txt"' $0
  Call un.ShowHelperMessage
  ${If} $0 != 0
    SetErrorLevel 2
    Abort "삭제하지 못했습니다."
  ${EndIf}

  ; Shortcuts and the entry belong to the installation the registry points at.
  ReadRegStr $1 HKCU "${UNINSTALL_KEY}" "InstallLocation"
  ${If} $1 == "$INSTDIR"
    Delete "$SMPROGRAMS\Soluthm\Soluthm.lnk"
    Delete "$SMPROGRAMS\Soluthm\Soluthm 런처.lnk"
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
