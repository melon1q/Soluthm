<!--
릴리스 노트 초안 틀.
1. 이 파일을 같은 폴더에 ReleaseNotes-v<버전>.md 로 복사해서 작성한다.
   아래에 한국어 틀과 영어 틀이 있으니 쓰지 않는 쪽은 지운다. 둘 다 올릴 때는 한 파일에 이어서 둔다.
2. <버전>, <이전버전>, <...> 자리를 채우고, 해당 없는 구역은 지운다.
3. 완성한 내용을 GitHub 릴리스 본문에 붙여 넣는다. 주석은 GitHub 화면에 보이지 않는다.

이전 릴리스 이후의 변경 확인:
  git log v<이전버전>..HEAD --oneline
SHA-256 확인 (패키징 후):
  Get-FileHash dist\SoluthmSetup-<버전>.exe, dist\Soluthm-<버전>.zip -Algorithm SHA256
-->

# Soluthm v<버전>

v<이전버전> 이후 <한두 문장 요약>.

## 새 기능

- **<기능 이름>**: <어디에서 어떻게 쓰는지>

## 개선

- <사용자가 체감하는 변화>

## 수정

- <어떤 상황에서 무엇이 잘못됐고, 이제 어떻게 되는지>

## 알아 둘 점

- <업데이트 후 달라지는 동작, 실기 확인이 덜 된 기능, 알려진 문제>

## 설치 및 업데이트

- 설치 파일은 `SoluthmSetup-<버전>.exe`, ZIP 배포본은 `Soluthm-<버전>.zip`입니다.

SHA-256:

```
<해시>  SoluthmSetup-<버전>.exe
<해시>  Soluthm-<버전>.zip
```

**Full Changelog**: https://github.com/melon1q/Soluthm/compare/v<이전버전>...v<버전>

<!-- ===== English template ===== -->

# Soluthm v<version>

<One or two sentences summarizing the changes> since v<previous>.

## New features

- **<Feature name>**: <where to find it and how to use it>

## Improvements

- <Change the player will notice>

## Fixes

- <What went wrong, when, and what happens now>

## Good to know

- <Behavior that changes after updating, features not yet verified on real hardware, known issues>

## Install and update

- Installer: `SoluthmSetup-<version>.exe`. Portable package: `Soluthm-<version>.zip`.

SHA-256:

```
<hash>  SoluthmSetup-<version>.exe
<hash>  Soluthm-<version>.zip
```

**Full Changelog**: https://github.com/melon1q/Soluthm/compare/v<previous>...v<version>
