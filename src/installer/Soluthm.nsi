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
Var RadioSoluthm
Var RadioTheme
Var ThemeText
Var RadioAuto
Var RadioManual

!define MUI_ICON "${ICON}"
!define MUI_UNICON "${ICON}"
!define MUI_ABORTWARNING

!define MUI_WELCOMEPAGE_TEXT "$(WelcomeText)"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE LeaveDirectory
!insertmacro MUI_PAGE_DIRECTORY
Page custom SongsPage SaveSongs
Page custom SkinPage LeaveSkinPage
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\Soluthm.exe"
!define MUI_FINISHPAGE_RUN_TEXT "$(RunText)"
!insertmacro MUI_PAGE_FINISH

!define MUI_PAGE_CUSTOMFUNCTION_LEAVE un.LeaveComponents
!insertmacro MUI_UNPAGE_COMPONENTS
!insertmacro MUI_UNPAGE_INSTFILES

; ---- texts ----------------------------------------------------------------------------------------
; The setup runs in the language of Windows, and in the first one here when it is none of them.
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Japanese"
!insertmacro MUI_LANGUAGE "Korean"

LangString WelcomeText ${LANG_ENGLISH} "This installs Soluthm ${VERSION}. Administrator rights are not needed.$\r$\n$\r$\nChoose your song folders, skin and update method here and they are set up with the installation. Keys can be changed on the game's key config screen.$\r$\n$\r$\nAn existing installation is updated or repaired. Close the game before you continue."
LangString WelcomeText ${LANG_JAPANESE} "Soluthm ${VERSION}をインストールします。管理者権限は必要ありません。$\r$\n$\r$\n曲フォルダー、スキン、アップデート方法を選ぶと、インストールと同時に設定します。キーはゲームのキー設定画面で変更できます。$\r$\n$\r$\nすでにインストールされている場合は、更新または修復します。続ける前にゲームを終了してください。"
LangString WelcomeText ${LANG_KOREAN} "Soluthm ${VERSION}을 설치합니다. 관리자 권한은 필요 없습니다.$\r$\n$\r$\n곡 폴더, 스킨, 업데이트 방식을 고르면 설치와 함께 설정합니다. 키는 게임의 키 설정 화면에서 바꿀 수 있습니다.$\r$\n$\r$\n이미 설치되어 있으면 업데이트·복구합니다. 계속하기 전에 게임을 종료하세요."
LangString RunText ${LANG_ENGLISH} "Run Soluthm"
LangString RunText ${LANG_JAPANESE} "Soluthmを起動"
LangString RunText ${LANG_KOREAN} "Soluthm 실행"
LangString ProtectedFolder ${LANG_ENGLISH} "The game writes files into its folder, so it cannot be installed in the Program Files or Windows folder."
LangString ProtectedFolder ${LANG_JAPANESE} "ゲームがインストール先にファイルを書き込むため、Program FilesやWindowsフォルダーにはインストールできません。"
LangString ProtectedFolder ${LANG_KOREAN} "게임이 설치 폴더에 파일을 쓰므로 Program Files나 Windows 폴더에는 설치할 수 없습니다."
LangString UseSubfolder ${LANG_ENGLISH} "The folder you chose holds other files, so Soluthm is installed in a subfolder.$\r$\n$INSTDIR\Soluthm$\r$\nContinue?"
LangString UseSubfolder ${LANG_JAPANESE} "選択したフォルダーにほかのファイルがあるため、サブフォルダーにインストールします。$\r$\n$INSTDIR\Soluthm$\r$\n続けますか？"
LangString UseSubfolder ${LANG_KOREAN} "선택한 폴더에 다른 파일이 있어 하위 폴더에 설치합니다.$\r$\n$INSTDIR\Soluthm$\r$\n계속할까요?"
LangString OverwritePortable ${LANG_ENGLISH} "This folder holds a Soluthm that was unpacked from an archive. Overwrite its program files?$\r$\nYour songs and skins are kept."
LangString OverwritePortable ${LANG_JAPANESE} "このフォルダーには、アーカイブを展開して使っていたSoluthmがあります。プログラムファイルを上書きしますか？$\r$\n曲とスキンはそのまま残ります。"
LangString OverwritePortable ${LANG_KOREAN} "이 폴더에 압축을 풀어 쓰던 Soluthm이 있습니다. 프로그램 파일을 덮어쓸까요?$\r$\n곡과 스킨은 그대로 둡니다."
LangString GameRunning ${LANG_ENGLISH} "The game is running. Close it, then continue."
LangString GameRunning ${LANG_JAPANESE} "ゲームが実行中です。ゲームを終了してから続けてください。"
LangString GameRunning ${LANG_KOREAN} "게임이 실행 중입니다. 게임을 종료한 뒤 계속하세요."
LangString FolderUnchecked ${LANG_ENGLISH} "Could not check the installation folder."
LangString FolderUnchecked ${LANG_JAPANESE} "インストール先のフォルダーを確認できませんでした。"
LangString FolderUnchecked ${LANG_KOREAN} "설치 폴더를 확인하지 못했습니다."
LangString OtherInstall ${LANG_ENGLISH} "The existing installation stays, and the uninstall entry and shortcuts will point to the new location.$\r$\n$1$\r$\nContinue?"
LangString OtherInstall ${LANG_JAPANESE} "既存のインストールはそのまま残り、アンインストール項目とショートカットは新しい場所を指すようになります。$\r$\n$1$\r$\n続けますか？"
LangString OtherInstall ${LANG_KOREAN} "기존 설치는 그대로 남고, 제거 항목과 바로가기는 새 위치를 가리킵니다.$\r$\n$1$\r$\n계속할까요?"
LangString SongsTitle ${LANG_ENGLISH} "Song Folders"
LangString SongsTitle ${LANG_JAPANESE} "曲フォルダー"
LangString SongsTitle ${LANG_KOREAN} "곡 폴더"
LangString SongsSubtitle ${LANG_ENGLISH} "Register the folders that hold your BMS songs."
LangString SongsSubtitle ${LANG_JAPANESE} "BMSの曲が入っているフォルダーを登録します。"
LangString SongsSubtitle ${LANG_KOREAN} "BMS 곡이 들어 있는 폴더를 등록합니다."
LangString SongsHelp ${LANG_ENGLISH} "No files are copied. The game builds the song list when it first starts. You can leave this empty and add folders in the game later."
LangString SongsHelp ${LANG_JAPANESE} "ファイルはコピーしません。曲リストはゲームの初回起動時に作成します。空のままにして、あとからゲームで追加することもできます。"
LangString SongsHelp ${LANG_KOREAN} "파일을 복사하지 않으며, 곡 목록은 게임이 처음 시작할 때 만듭니다. 비워 두고 나중에 게임에서 추가해도 됩니다."
LangString AddFolder ${LANG_ENGLISH} "Add Folder..."
LangString AddFolder ${LANG_JAPANESE} "フォルダー追加..."
LangString AddFolder ${LANG_KOREAN} "폴더 추가..."
LangString RemoveFolder ${LANG_ENGLISH} "Remove"
LangString RemoveFolder ${LANG_JAPANESE} "リストから削除"
LangString RemoveFolder ${LANG_KOREAN} "목록에서 제거"
LangString ChooseSongs ${LANG_ENGLISH} "Choose a BMS song folder"
LangString ChooseSongs ${LANG_JAPANESE} "BMSの曲フォルダーを選択"
LangString ChooseSongs ${LANG_KOREAN} "BMS 곡 폴더 선택"
LangString SkinTitle ${LANG_ENGLISH} "Skin and Updates"
LangString SkinTitle ${LANG_JAPANESE} "スキンとアップデート"
LangString SkinTitle ${LANG_KOREAN} "스킨과 업데이트"
LangString SkinSubtitle ${LANG_ENGLISH} "Choose the skin and how the game is updated."
LangString SkinSubtitle ${LANG_JAPANESE} "ゲームに適用するスキンとアップデート方法を選びます。"
LangString SkinSubtitle ${LANG_KOREAN} "게임에 적용할 스킨과 업데이트 방식을 고릅니다."
LangString KeepSettings ${LANG_ENGLISH} "Keep the current settings"
LangString KeepSettings ${LANG_JAPANESE} "現在の設定を維持"
LangString KeepSettings ${LANG_KOREAN} "현재 설정 유지"
LangString DefaultSkin ${LANG_ENGLISH} "Soluthm default skin"
LangString DefaultSkin ${LANG_JAPANESE} "Soluthmの標準スキン"
LangString DefaultSkin ${LANG_KOREAN} "Soluthm 기본 스킨"
LangString ImportSkin ${LANG_ENGLISH} "Import an LR2 skin folder you have"
LangString ImportSkin ${LANG_JAPANESE} "手持ちのLR2スキンフォルダーを取り込む"
LangString ImportSkin ${LANG_KOREAN} "가지고 있는 LR2 스킨 폴더 가져오기"
LangString Browse ${LANG_ENGLISH} "Browse..."
LangString Browse ${LANG_JAPANESE} "参照..."
LangString Browse ${LANG_KOREAN} "찾아보기..."
LangString ThemeHelp ${LANG_ENGLISH} "It is copied to the Theme folder of the installation. Screens the theme does not have use the default skin."
LangString ThemeHelp ${LANG_JAPANESE} "インストール先のThemeフォルダーにコピーします。テーマにない画面は標準スキンで表示します。"
LangString ThemeHelp ${LANG_KOREAN} "설치 위치의 Theme 폴더로 복사합니다. 테마에 없는 화면은 기본 스킨이 그립니다."
LangString Updates ${LANG_ENGLISH} "Updates"
LangString Updates ${LANG_JAPANESE} "アップデート"
LangString Updates ${LANG_KOREAN} "업데이트"
LangString UpdateAuto ${LANG_ENGLISH} "Automatic (check when the game starts and install without asking)"
LangString UpdateAuto ${LANG_JAPANESE} "自動（ゲームの起動時に確認し、確認なしでインストール）"
LangString UpdateAuto ${LANG_KOREAN} "자동 (게임을 시작할 때 확인하고 묻지 않고 설치)"
LangString UpdateManual ${LANG_ENGLISH} "Manual (check yourself in the game settings, Other › Updates)"
LangString UpdateManual ${LANG_JAPANESE} "手動（ゲーム設定の「その他」›「アップデート」で確認）"
LangString UpdateManual ${LANG_KOREAN} "수동 (게임 설정의 기타 › 업데이트에서 직접 확인)"
LangString UpdateHelp ${LANG_ENGLISH} "New versions are downloaded from GitHub (melon1q/Soluthm) and checked with SHA-256. The setup file is not code signed."
LangString UpdateHelp ${LANG_JAPANESE} "新しいバージョンはGitHub（melon1q/Soluthm）からダウンロードし、SHA-256を確認します。セットアップファイルにコード署名はありません。"
LangString UpdateHelp ${LANG_KOREAN} "새 버전은 GitHub(melon1q/Soluthm)에서 받고 SHA-256을 확인합니다. 설치 파일에 코드 서명은 없습니다."
LangString ChooseSkin ${LANG_ENGLISH} "Choose an LR2 skin folder"
LangString ChooseSkin ${LANG_JAPANESE} "LR2スキンフォルダーを選択"
LangString ChooseSkin ${LANG_KOREAN} "LR2 스킨 폴더 선택"
LangString NoSkinFile ${LANG_ENGLISH} "Choose a folder that holds an LR2 skin file (.lr2skin)."
LangString NoSkinFile ${LANG_JAPANESE} "LR2スキンファイル（.lr2skin）があるフォルダーを選んでください。"
LangString NoSkinFile ${LANG_KOREAN} "LR2 스킨 파일(.lr2skin)이 있는 폴더를 고르세요."
LangString InstallFailed ${LANG_ENGLISH} "Installation failed."
LangString InstallFailed ${LANG_JAPANESE} "インストールできませんでした。"
LangString InstallFailed ${LANG_KOREAN} "설치하지 못했습니다."
LangString SectionStartMenu ${LANG_ENGLISH} "Start menu shortcuts"
LangString SectionStartMenu ${LANG_JAPANESE} "スタートメニューのショートカット"
LangString SectionStartMenu ${LANG_KOREAN} "시작 메뉴 바로가기"
LangString SectionDesktop ${LANG_ENGLISH} "Desktop shortcut"
LangString SectionDesktop ${LANG_JAPANESE} "デスクトップのショートカット"
LangString SectionDesktop ${LANG_KOREAN} "바탕 화면 바로가기"
LangString SavingSettings ${LANG_ENGLISH} "Saving the song folder, skin and update settings..."
LangString SavingSettings ${LANG_JAPANESE} "曲フォルダー・スキン・アップデートの設定を保存しています..."
LangString SavingSettings ${LANG_KOREAN} "곡 폴더·스킨·업데이트 설정을 저장하는 중..."
LangString SettingsFailed ${LANG_ENGLISH} "Could not save the settings. Set them in the game."
LangString SettingsFailed ${LANG_JAPANESE} "設定を保存できませんでした。ゲームで設定してください。"
LangString SettingsFailed ${LANG_KOREAN} "설정을 저장하지 못했습니다. 게임에서 설정하세요."
LangString AboutProgram ${LANG_ENGLISH} "The game, the skin editor and the default skins."
LangString AboutProgram ${LANG_JAPANESE} "ゲーム、スキンエディター、標準スキンです。"
LangString AboutProgram ${LANG_KOREAN} "게임, 스킨 에디터와 기본 스킨입니다."
LangString AboutStartMenu ${LANG_ENGLISH} "Adds shortcuts to the game and the uninstaller to the Start menu."
LangString AboutStartMenu ${LANG_JAPANESE} "ゲームとアンインストールのショートカットをスタートメニューに作成します。"
LangString AboutStartMenu ${LANG_KOREAN} "게임과 제거 바로가기를 시작 메뉴에 만듭니다."
LangString AboutDesktop ${LANG_ENGLISH} "Adds a shortcut to the game to the desktop."
LangString AboutDesktop ${LANG_JAPANESE} "デスクトップにゲームのショートカットを作成します。"
LangString AboutDesktop ${LANG_KOREAN} "바탕 화면에 게임 바로가기를 만듭니다."
LangString RemoveFailed ${LANG_ENGLISH} "Could not uninstall."
LangString RemoveFailed ${LANG_JAPANESE} "アンインストールできませんでした。"
LangString RemoveFailed ${LANG_KOREAN} "삭제하지 못했습니다."
LangString RemoveProgram ${LANG_ENGLISH} "Soluthm program"
LangString RemoveProgram ${LANG_JAPANESE} "Soluthmプログラム"
LangString RemoveProgram ${LANG_KOREAN} "Soluthm 프로그램"
LangString RemoveData ${LANG_ENGLISH} "Settings and play records (%APPDATA%\BmsPlayer)"
LangString RemoveData ${LANG_JAPANESE} "設定とプレイ記録（%APPDATA%\BmsPlayer）"
LangString RemoveData ${LANG_KOREAN} "설정과 플레이 기록 (%APPDATA%\BmsPlayer)"
LangString AboutRemove ${LANG_ENGLISH} "Deletes the installed files and shortcuts. Songs you added (Songs) and skins you imported (Theme) are kept."
LangString AboutRemove ${LANG_JAPANESE} "インストールしたファイルとショートカットを削除します。自分で入れた曲（Songs）と取り込んだスキン（Theme）は残します。"
LangString AboutRemove ${LANG_KOREAN} "설치한 파일과 바로가기를 지웁니다. 직접 넣은 곡(Songs)과 가져온 스킨(Theme)은 남깁니다."
LangString AboutData ${LANG_ENGLISH} "Deletes all settings, play records and favorites. This cannot be undone."
LangString AboutData ${LANG_JAPANESE} "設定、プレイ記録、お気に入りをすべて削除します。元に戻せません。"
LangString AboutData ${LANG_KOREAN} "설정, 플레이 기록, 즐겨찾기를 모두 지웁니다. 되돌릴 수 없습니다."
LangString ConfirmData ${LANG_ENGLISH} "All settings, play records and favorites will be deleted. This cannot be undone.$\r$\n$APPDATA\BmsPlayer$\r$\nContinue?"
LangString ConfirmData ${LANG_JAPANESE} "設定、プレイ記録、お気に入りをすべて削除します。元に戻せません。$\r$\n$APPDATA\BmsPlayer$\r$\n続けますか？"
LangString ConfirmData ${LANG_KOREAN} "설정, 플레이 기록, 즐겨찾기를 모두 지웁니다. 되돌릴 수 없습니다.$\r$\n$APPDATA\BmsPlayer$\r$\n계속할까요?"
LangString UninstallLink ${LANG_ENGLISH} "Uninstall Soluthm"
LangString UninstallLink ${LANG_JAPANESE} "Soluthm アンインストール"
LangString UninstallLink ${LANG_KOREAN} "Soluthm 제거"

!macro DeleteUninstallLinks
  Delete "$SMPROGRAMS\Soluthm\Soluthm 제거.lnk"
  Delete "$SMPROGRAMS\Soluthm\Uninstall Soluthm.lnk"
  Delete "$SMPROGRAMS\Soluthm\Soluthm アンインストール.lnk"
!macroend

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
    MessageBox MB_OK|MB_ICONEXCLAMATION "$(ProtectedFolder)"
    Abort
  ${ElseIf} $0 == 2
    MessageBox MB_YESNO|MB_ICONQUESTION "$(UseSubfolder)" IDYES +2
    Abort
    StrCpy $INSTDIR "$INSTDIR\Soluthm"
    Goto check
  ${ElseIf} $0 == 3
    MessageBox MB_YESNO|MB_ICONQUESTION "$(OverwritePortable)" IDYES +2
    Abort
  ${ElseIf} $0 == 4
    MessageBox MB_OK|MB_ICONEXCLAMATION "$(GameRunning)"
    Abort
  ${ElseIf} $0 != 0
    MessageBox MB_OK|MB_ICONEXCLAMATION "$(FolderUnchecked)"
    Abort
  ${EndIf}

  ReadRegStr $1 HKCU "${UNINSTALL_KEY}" "InstallLocation"
  ${If} $1 != ""
  ${AndIf} $1 != "$INSTDIR"
  ${AndIf} ${FileExists} "$1\install-manifest.txt"
    MessageBox MB_YESNO|MB_ICONQUESTION "$(OtherInstall)" IDYES +2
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
    StrCpy $SkinMode "soluthm"
  ${EndIf}
FunctionEnd

; ---- song folders page ----------------------------------------------------------------------------
Function SongsPage
  Call ReadCurrent
  !insertmacro MUI_HEADER_TEXT "$(SongsTitle)" "$(SongsSubtitle)"
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}

  ${NSD_CreateLabel} 0 0 100% 18u "$(SongsHelp)"
  Pop $0
  ${NSD_CreateListBox} 0 21u 100% 96u ""
  Pop $SongList
  ${NSD_AddStyle} $SongList ${WS_HSCROLL}
  SendMessage $SongList ${LB_SETHORIZONTALEXTENT} 2000 0
  ${NSD_CreateButton} 0 121u 70u 15u "$(AddFolder)"
  Pop $0
  ${NSD_OnClick} $0 AddSong
  ${NSD_CreateButton} 74u 121u 70u 15u "$(RemoveFolder)"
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
  nsDialogs::SelectFolderDialog "$(ChooseSongs)" ""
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
  !insertmacro MUI_HEADER_TEXT "$(SkinTitle)" "$(SkinSubtitle)"
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}

  ${NSD_CreateFirstRadioButton} 0 0 100% 11u "$(KeepSettings)"
  Pop $RadioKeep
  ${NSD_CreateAdditionalRadioButton} 0 11u 100% 11u "$(DefaultSkin)"
  Pop $RadioSoluthm
  ${NSD_CreateAdditionalRadioButton} 0 22u 100% 11u "$(ImportSkin)"
  Pop $RadioTheme
  ${NSD_CreateText} 12u 34u 230u 13u "$ThemePath"
  Pop $ThemeText
  ${NSD_CreateButton} 246u 33u 54u 15u "$(Browse)"
  Pop $0
  ${NSD_OnClick} $0 BrowseTheme
  ${NSD_CreateLabel} 12u 49u -12u 17u "$(ThemeHelp)"
  Pop $0

  ${NSD_CreateLabel} 0 82u 100% 10u "$(Updates)"
  Pop $0
  ${NSD_CreateFirstRadioButton} 0 93u 100% 11u "$(UpdateAuto)"
  Pop $RadioAuto
  ${NSD_CreateAdditionalRadioButton} 0 104u 100% 11u "$(UpdateManual)"
  Pop $RadioManual
  ${NSD_CreateLabel} 0 118u 100% 18u "$(UpdateHelp)"
  Pop $0

  ${If} $SettingsExist != 1
    EnableWindow $RadioKeep 0
  ${EndIf}
  ${If} $SkinMode == "keep"
    ${NSD_Check} $RadioKeep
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
  nsDialogs::SelectFolderDialog "$(ChooseSkin)" "$ThemePath"
  Pop $0
  ${If} $0 != error
    ${NSD_SetText} $ThemeText "$0"
    ${NSD_Uncheck} $RadioKeep
    ${NSD_Uncheck} $RadioSoluthm
    ${NSD_Check} $RadioTheme
  ${EndIf}
FunctionEnd

Function SaveSkin
  StrCpy $SkinMode "keep"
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
      MessageBox MB_OK|MB_ICONEXCLAMATION "$(NoSkinFile)"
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
    Abort "$(InstallFailed)"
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
  ; 0.5.5 no longer ships the launcher: an update removes SoluthmLauncher.exe (it is not in the new
  ; manifest), so its shortcuts from an earlier version go too, silent updates included.
  Delete "$SMPROGRAMS\Soluthm\Soluthm 런처.lnk"
  Delete "$DESKTOP\Soluthm 런처.lnk"
SectionEnd

; A silent update leaves shortcuts alone, so one the user deleted does not come back.
Section "$(SectionStartMenu)" SecStartMenu
  ${If} ${Silent}
  ${AndIf} $Upgrade == 1
    Return
  ${EndIf}
  SetOutPath "$INSTDIR"
  CreateDirectory "$SMPROGRAMS\Soluthm"
  CreateShortcut "$SMPROGRAMS\Soluthm\Soluthm.lnk" "$INSTDIR\Soluthm.exe"
  !insertmacro DeleteUninstallLinks ; an earlier setup may have run in another language
  CreateShortcut "$SMPROGRAMS\Soluthm\$(UninstallLink).lnk" "$INSTDIR\Uninstall.exe"
SectionEnd

Section "$(SectionDesktop)" SecDesktop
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
    DetailPrint "$(SavingSettings)"
    Call WriteChoices
    StrCpy $0 "-1"
    ClearErrors
    ExecWait '"$PLUGINSDIR\${HELPER_NAME}" --apply-settings --dir "$INSTDIR" --choices "$PLUGINSDIR\choices.txt" --message "$PLUGINSDIR\message.txt"' $0
    ${If} ${FileExists} "$PLUGINSDIR\message.txt"
      Call ShowHelperMessage
    ${ElseIf} $0 != 0
      MessageBox MB_OK|MB_ICONEXCLAMATION "$(SettingsFailed)"
    ${EndIf}
  ${EndIf}
  SetOutPath "$INSTDIR" ; the working folder of the program started from the last page
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecProgram} "$(AboutProgram)"
  !insertmacro MUI_DESCRIPTION_TEXT ${SecStartMenu} "$(AboutStartMenu)"
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "$(AboutDesktop)"
!insertmacro MUI_FUNCTION_DESCRIPTION_END

; ---- uninstall -----------------------------------------------------------------------------------
Section "un.$(RemoveProgram)" UnProgram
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
    Abort "$(RemoveFailed)"
  ${EndIf}

  ; Shortcuts and the entry belong to the installation the registry points at.
  ReadRegStr $1 HKCU "${UNINSTALL_KEY}" "InstallLocation"
  ${If} $1 == "$INSTDIR"
    Delete "$SMPROGRAMS\Soluthm\Soluthm.lnk"
    Delete "$SMPROGRAMS\Soluthm\Soluthm 런처.lnk"
    !insertmacro DeleteUninstallLinks
    RMDir "$SMPROGRAMS\Soluthm"
    Delete "$DESKTOP\Soluthm.lnk"
    Delete "$DESKTOP\Soluthm 런처.lnk"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
  ${EndIf}

  Delete "$INSTDIR\Uninstall.exe"
  SetOutPath "$TEMP"
  RMDir "$INSTDIR" ; only when empty: the user's songs and skins keep it
SectionEnd

Section /o "un.$(RemoveData)" UnData
SectionEnd

!insertmacro MUI_UNFUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${UnProgram} "$(AboutRemove)"
  !insertmacro MUI_DESCRIPTION_TEXT ${UnData} "$(AboutData)"
!insertmacro MUI_UNFUNCTION_DESCRIPTION_END

Function un.onInit
  StrCpy $UserData 0
FunctionEnd

Function un.LeaveComponents
  StrCpy $UserData 0
  ${If} ${SectionIsSelected} ${UnData}
    MessageBox MB_YESNO|MB_ICONEXCLAMATION|MB_DEFBUTTON2 "$(ConfirmData)" IDYES +2
    Abort
    StrCpy $UserData 1
  ${EndIf}
FunctionEnd
