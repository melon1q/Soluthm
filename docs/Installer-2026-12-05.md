# 설치 프로그램과 자동 업데이트 (2026-12-05)

`SoluthmSetup-<버전>.exe` 하나로 설치, 1회 설정, 업데이트·복구, 삭제를 합니다. 설치 프레임워크(Inno Setup, NSIS)를 쓰지 않는 저장소 내 Win32 C++ 대상이며, 게임의 설정 코드를 그대로 씁니다.

## 설치

- 현재 사용자용 설치입니다. 기본 위치는 `%LOCALAPPDATA%\Programs\Soluthm`이고 관리자 권한이 필요 없습니다.
- 게임이 exe 옆(`Songs`, `Theme`, `Assets`)에 파일을 쓰므로 `Program Files`와 Windows 폴더는 거부합니다.
- 고른 폴더에 다른 파일이 있으면 그 아래 `Soluthm` 폴더를 씁니다.
- 게임이 실행 중이면 설치·삭제·업데이트를 하지 않습니다.

| 화면 | 내용 |
| --- | --- |
| 시작 | 설치(또는 업데이트·복구·설정 다시 하기) / 삭제 |
| 설치 위치 | 폴더, 시작 메뉴·바탕 화면 바로가기, 업데이트 방식(자동/수동) |
| 곡 폴더 | 폴더 등록·제거. 파일을 복사하지 않고, 색인은 게임이 처음 시작할 때 만듭니다. |
| 스킨 | 현재 설정 유지 / 기본 LR2 / Soluthm 기본 / 가진 LR2 스킨 폴더 가져오기(`Theme\<이름>`으로 복사) |
| 키 설정 | 5K·7K·9K·10K·14K의 레인별 키보드 키 또는 컨트롤러 버튼 |
| 요약 → 진행 → 완료 | 설치 후 바로 게임 실행 |

다시 실행하면 설정 단계의 기본값은 현재 설정입니다. 같은 이름의 테마는 덮어쓰지 않고 `이름 (2)`로 복사합니다.

가져온 테마에 없는 선곡·결정·플레이·결과 화면은 기본 LR2 스킨으로 채웁니다.

## 삭제

Windows 설정의 앱 목록, 시작 메뉴의 `Soluthm 제거`, 설치 폴더의 `SoluthmMaintenance.exe`, 설치 파일의 `삭제`에서 할 수 있습니다.

- `install-manifest.txt`에 적힌 파일만 지웁니다. 직접 넣은 곡(`Songs`)과 가져온 스킨(`Theme`)은 남습니다.
- 설정·기록(`%APPDATA%\BmsPlayer`)은 기본으로 남깁니다. 체크박스를 켜고 확인창에서 동의해야 지웁니다.

## 업데이트

설치할 때 고르고, 이후에는 런처의 `고급` 탭에서 바꿉니다(`keybindings.ini`의 `[Update] Mode=auto|manual`).

- **자동**: 게임이나 런처를 시작할 때 약 3초 안에 새 버전을 확인합니다. 있으면 묻지 않고 내려받아 설치한 뒤 원래 프로그램을 다시 엽니다. 확인에 실패하면 그대로 실행합니다.
- **수동**: 런처의 `업데이트 확인` 또는 `SoluthmMaintenance.exe`의 `업데이트 확인`을 눌렀을 때만 확인하고, 설치 전에 묻습니다.
- 설치 프로그램으로 설치한 폴더에서만 동작합니다. ZIP을 풀어 쓰는 경우와 개발 빌드는 네트워크에 접속하지 않습니다.
- 명령줄 인자를 주고 실행하면 확인하지 않습니다.
- 파일 교체에 실패하면 이전 버전으로 되돌립니다. 설정·기록·곡·가져온 스킨은 건드리지 않습니다.

### 새 버전 게시 방법

자동 업데이트는 https://github.com/melon1q/Soluthm 의 릴리스에 설치 파일이 올라간 뒤부터 동작합니다.

1. `src/AppVersion.h`의 버전을 올립니다.
2. Release 빌드: `cmake --build Build-Release --config Release --target BmsPlayer SoluthmLauncher SoluthmSkinEditor SoluthmSetupStub`
3. 패키징: `powershell -ExecutionPolicy Bypass -File tools/Package.ps1 -Installer`
4. 태그 `v<버전>`으로 릴리스를 만들고 `dist/SoluthmSetup-<버전>.exe`를 첨부합니다. 파일 이름은 바꾸지 마세요.

게임은 릴리스 목록에서 초안이 아니고(pre-release 포함), 이름이 `SoluthmSetup-*.exe`이며, GitHub가 SHA-256 digest를 제공하는 첨부 중 현재보다 높은 최신 버전을 고릅니다. 2026-12-05 계획 시점의 공개 태그는 `v0.4.0`까지이고 소스 버전은 `0.9.0-beta.1`이었습니다.

### 신뢰 범위

실행 파일에 코드 서명이 없습니다. 신뢰 근거는 HTTPS, 고정된 다운로드 주소(`https://github.com/melon1q/Soluthm/releases/download/`), GitHub가 알려 주는 SHA-256뿐입니다. **GitHub 계정이 탈취되면 자동 모드는 악성 설치 파일도 설치합니다.** 계정에 2단계 인증을 켜 두고, 이 위험을 받아들이기 어려우면 수동을 쓰세요.

## 구조

| 파일 | 역할 |
| --- | --- |
| `src/installer/InstallerCore.h` | 창 없는 로직: 페이로드, 설치·삭제, 1회 설정 저장 |
| `src/installer/UpdateCheck.h` | 버전 비교, 릴리스 선택, SHA-256 |
| `src/installer/Installer.cpp` | 마법사 창, 바로가기·레지스트리, 업데이트 실행 |
| `src/UpdateLaunch.h` | 게임·런처 시작 시 확인 호출 |
| `src/KeyConfigModel.h` | 게임 키 설정 화면과 설치기가 함께 쓰는 키 교환 규칙 |
| `cmake/Installer.cmake` | `SoluthmSetupStub`, `SoluthmInstallerTests` |

설치 파일은 `SoluthmSetupStub.exe` 뒤에 패키지 파일을 붙인 형태입니다. 설치 폴더에 남는 `SoluthmMaintenance.exe`는 파일이 붙지 않은 같은 stub입니다.

설정을 저장할 때의 순서가 중요합니다. 새 프로필에서는 기본 LR2 스킨 적용 표시를 먼저 남기고, 키를 저장하기 전에 게임의 1회성 키 배치 이관을 먼저 실행합니다. 순서를 바꾸면 첫 실행 때 스킨이 빠지거나 키가 기본값으로 덮입니다.

## 검증 범위

- `SoluthmInstallerTests`: 임시 폴더에서 패킹·설치·실패 시 복원·삭제, 테마 가져오기와 설정 저장, 키 교환, 릴리스 선택과 해시 비교.
- 확인하지 않은 것: 마법사 창의 실제 조작, 컨트롤러 입력, 레지스트리·바로가기 생성, GitHub에서 받아 갱신하는 전 과정(설치 파일이 게시되기 전).
