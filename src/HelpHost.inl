// The windows of the menu bar's help menu: the usage guide and "About Soluthm". Both reuse the chart
// window slot (ChartInfoWindow.inl), so the game window is disabled while one is up and its keys stay here.
// The guide describes the default bindings; check it against ControlHost.inl when a control changes.

constexpr int ID_HELP_TOPICS = 3301, ID_HELP_TEXT = 3302, ID_HELP_CLOSE = 3303, ID_HELP_WEB = 3304;
constexpr const wchar_t* helpSourceUrl = L"https://github.com/melon1q/Soluthm";

struct HelpText {
    const wchar_t *korean, *english, *japanese;
    std::wstring get() const {
        const auto language = effectiveSettingsLanguage();
        return language == SettingsLanguage::Korean ? korean : language == SettingsLanguage::Japanese ? japanese : english;
    }
};
struct HelpTopic { HelpText title, body; };

constexpr std::array<HelpTopic, 6> helpTopics{{
    {{L"시작하기", L"Getting Started", L"はじめに"},
     {L"Soluthm에는 테스트 곡만 들어 있습니다. 가지고 있는 BMS·bmson 곡을 추가해서 플레이합니다.\n\n"
      L"1. F1(설정) → 곡 관리에서 곡 폴더를 등록하거나, 폴더·압축 파일을 게임 창에 끌어다 놓습니다.\n"
      L"2. 실행 파일 옆 Songs 폴더에 직접 넣었다면 F2로 다시 검색합니다.\n"
      L"3. ↑ / ↓로 곡을 고르고 Enter로 플레이합니다.\n\n"
      L"곡이 보이지 않으면 숫자 1을 눌러 키 모드 필터를 ALL로 바꾸세요.\n\n"
      L"[Soluthm Test 폴더]\n"
      L"Audio Check : 왼쪽, 오른쪽, 양쪽, 저음·중음·고음, 건반별 키음을 차례로 확인합니다. 오토플레이로도 됩니다.\n"
      L"Judge Timing : 비프음에 맞춰 가운데 건반을 치면, 치우침이 있을 때 결과 화면을 나가면서 판정 보정을 제안합니다.",
      L"Soluthm comes with test songs only. Add your own BMS or bmson library.\n\n"
      L"1. Press F1 and register song folders under Songs, or drop a folder or archive on the game window.\n"
      L"2. If you copied songs into the Songs folder next to the program, press F2 to rescan.\n"
      L"3. Pick a chart with Up / Down and press Enter to play.\n\n"
      L"If a chart is missing, press number 1 until the key mode filter shows ALL.\n\n"
      L"[Soluthm Test folder]\n"
      L"Audio Check : left, right, both, low / mid / high beeps, then the key sound of each key. Auto play works too.\n"
      L"Judge Timing : hit the center key on the beep. If you are consistently early or late, an offset is suggested when you leave the result.",
      L"Soluthmにはテスト曲のみ含まれています。お持ちのBMS・bmsonを追加して遊びます。\n\n"
      L"1. F1（設定）の曲管理で曲フォルダーを登録するか、フォルダーや圧縮ファイルをゲーム画面にドロップします。\n"
      L"2. 実行ファイル横のSongsフォルダーに入れた場合はF2で再検索します。\n"
      L"3. ↑ / ↓で曲を選び、Enterでプレイします。\n\n"
      L"曲が表示されないときは、数字の1でキーモードフィルターをALLにしてください。\n\n"
      L"[Soluthm Testフォルダー]\n"
      L"Audio Check : 左、右、両方、低音・中音・高音、各鍵盤のキー音を順に確認します。オートプレイでも使えます。\n"
      L"Judge Timing : ビープ音に合わせて中央の鍵盤を叩きます。ずれの傾向があれば、リザルトを出るときに判定補正を提案します。"}},
    {{L"선곡 조작", L"Song Select", L"選曲の操作"},
     {L"START는 Q, SELECT는 W입니다. 아래는 기본 배치이며 키 설정에서 바꿀 수 있습니다.\n\n"
      L"↑ / ↓, 스크래치, 휠 : 곡 이동\n"
      L"Enter / → : 폴더 열기, 곡이면 플레이\n"
      L"← : 폴더 닫기 (맨 위에서는 정렬 바꾸기)\n"
      L"1 / 3 / 5 / 7번 건반(Z X C V) : 플레이 / 연습 / 오토플레이 / 리플레이\n"
      L"6번 건반(F), 숫자 4 : 리플레이 칸 바꾸기\n"
      L"숫자 1 / 2 : 키 모드 필터 / 정렬\n"
      L"숫자 6 / 8 / 9 : 키 설정 / 같은 폴더 보기 / 채보 오류 정보\n\n"
      L"F1 설정   F2 다시 검색   F3 리소스 표시   F4 전체화면\n"
      L"F5 성능 프로파일러   F6 스크린샷\n"
      L"F8 즐겨찾기\n"
      L"F11 인터넷 랭킹   F12 스킨 선택\n"
      L"Esc를 1.5초 누르고 있으면 종료합니다.\n\n"
      L"[START를 누른 채]\n"
      L"1 / 2번 : 1P 배치 바꾸기\n"
      L"3 / 5번 : 게이지 / HI-SPEED FIX\n"
      L"4번 : DP 옵션\n"
      L"6 / 7번 : 2P 배치 바꾸기\n"
      L"스크래치, ↑ / ↓, 휠 : 타깃",
      L"START is Q and SELECT is W. These are the default bindings; change them in key settings.\n\n"
      L"Up / Down, scratch, wheel : move through the list\n"
      L"Enter / Right : open a folder or play the chart\n"
      L"Left : close the folder (change sorting at the root)\n"
      L"Keys 1 / 3 / 5 / 7 (Z X C V) : play / practice / auto play / replay\n"
      L"Key 6 (F), number 4 : change the replay slot\n"
      L"Numbers 1 / 2 : key mode filter / sorting\n"
      L"Numbers 6 / 8 / 9 : key settings / same folder / chart errors\n\n"
      L"F1 settings   F2 rescan   F3 resource usage   F4 full screen\n"
      L"F5 frame profiler   F6 screenshot\n"
      L"F8 favorite\n"
      L"F11 Internet Ranking   F12 skin selection\n"
      L"Hold Esc for 1.5 seconds to quit.\n\n"
      L"[While holding START]\n"
      L"Keys 1 / 2 : 1P arrangement\n"
      L"Keys 3 / 5 : gauge / HI-SPEED FIX\n"
      L"Key 4 : DP option\n"
      L"Keys 6 / 7 : 2P arrangement\n"
      L"Scratch, Up / Down, wheel : target",
      L"STARTはQ、SELECTはWです。以下は初期配置で、キー設定で変更できます。\n\n"
      L"↑ / ↓、スクラッチ、ホイール : 曲の移動\n"
      L"Enter / → : フォルダーを開く、曲ならプレイ\n"
      L"← : フォルダーを閉じる（最上位ではソート変更）\n"
      L"1 / 3 / 5 / 7鍵（Z X C V） : プレイ / 練習 / オートプレイ / リプレイ\n"
      L"6鍵（F）、数字4 : リプレイ枠の切り替え\n"
      L"数字1 / 2 : キーモードフィルター / ソート\n"
      L"数字6 / 8 / 9 : キー設定 / 同じフォルダー / 譜面エラー情報\n\n"
      L"F1 設定   F2 再検索   F3 リソース表示   F4 全画面\n"
      L"F5 フレームプロファイラー   F6 スクリーンショット\n"
      L"F8 お気に入り\n"
      L"F11 インターネットランキング   F12 スキン選択\n"
      L"Escを1.5秒押し続けると終了します。\n\n"
      L"[STARTを押しながら]\n"
      L"1 / 2鍵 : 1P配置の切り替え\n"
      L"3 / 5鍵 : ゲージ / HI-SPEED FIX\n"
      L"4鍵 : DPオプション\n"
      L"6 / 7鍵 : 2P配置の切り替え\n"
      L"スクラッチ、↑ / ↓、ホイール : ターゲット"}},
    {{L"플레이 방법", L"Playing", L"プレイ方法"},
     {L"위에서 내려오는 노트가 판정선에 닿을 때 해당 키를 누릅니다. 긴 노트는 끝까지 누릅니다.\n"
      L"클리어 조건은 고른 게이지에 따라 다릅니다.\n\n"
      L"[기본 7키 배치]\n"
      L"스크래치 : 왼쪽 Shift / 왼쪽 Ctrl\n"
      L"건반 1~7 : Z S X D C F V\n\n"
      L"[플레이 중]\n"
      L"START + 홀수 / 짝수 건반 : 배속 낮춤 / 높임\n"
      L"START + 스크래치, ↑ / ↓, 휠 : 레인 커버\n"
      L"START 두 번 : 레인 커버 켜기·끄기\n"
      L"Esc 또는 START + SELECT 1초 : 중단\n\n"
      L"일시정지 키는 없습니다. F1로 설정을 열면 곡이 멈추고, 닫은 뒤 아무 키나 누르면 이어집니다(Esc는 중단).\n"
      L"다른 창으로 전환하면 플레이가 중단됩니다.\n\n"
      L"[연습]\n"
      L"곡에서 3번 건반을 누르면 구간·게이지·판정 폭·속도를 정하고 1번 건반으로 시작합니다.\n"
      L"메뉴의 채보 → 채보 미리보기에서 마디를 끌어 구간을 고를 수도 있습니다.\n\n"
      L"[기록 분석]\n"
      L"메뉴의 플레이 → 플레이 기록 분석에서 지난 플레이의 타이밍, 게이지 변화, 레인별 정확도와 채보의 패턴 레이더를 봅니다.\n"
      L"같은 창의 실력 프로필은 가능한 난이도와 패턴별 강점·약점을 보여 줍니다.",
      L"Press each lane's key as its note reaches the judgment line, and hold long notes to their end.\n"
      L"The clear condition depends on the gauge you choose.\n\n"
      L"[Default 7-key bindings]\n"
      L"Scratch : Left Shift / Left Ctrl\n"
      L"Keys 1-7 : Z S X D C F V\n\n"
      L"[During play]\n"
      L"START + odd / even key : scroll speed down / up\n"
      L"START + scratch, Up / Down, wheel : lane cover\n"
      L"START twice : lane cover on / off\n"
      L"Esc, or START + SELECT for 1 second : end the run\n\n"
      L"There is no pause key. Opening settings with F1 holds the song; after closing, press any key to go on (Esc ends it).\n"
      L"Switching to another window ends the run.\n\n"
      L"[Practice]\n"
      L"Press key 3 on a chart, set the section, gauge, timing window and speed, then start with key 1.\n"
      L"You can also drag across bars in Chart > Chart Preview to choose a section.\n\n"
      L"[Analysis]\n"
      L"Play > Play History Analysis shows the timing, gauge and per-lane accuracy of past plays, and a radar of the chart's patterns.\n"
      L"The skill profile in the same window shows the levels within your reach and your strengths and weaknesses by pattern.",
      L"ノーツが判定ラインに重なるときに対応するキーを押します。ロングノーツは最後まで押します。\n"
      L"クリア条件は選んだゲージによって変わります。\n\n"
      L"[初期の7キー配置]\n"
      L"スクラッチ : 左Shift / 左Ctrl\n"
      L"鍵盤1～7 : Z S X D C F V\n\n"
      L"[プレイ中]\n"
      L"START + 奇数 / 偶数鍵 : ハイスピードを下げる / 上げる\n"
      L"START + スクラッチ、↑ / ↓、ホイール : レーンカバー\n"
      L"START 2回 : レーンカバーのオン・オフ\n"
      L"Esc、またはSTART + SELECTを1秒 : 中断\n\n"
      L"一時停止キーはありません。F1で設定を開くと曲が止まり、閉じたあと何かキーを押すと再開します（Escは中断）。\n"
      L"別のウィンドウに切り替えるとプレイは中断されます。\n\n"
      L"[練習]\n"
      L"曲で3鍵を押し、区間・ゲージ・判定幅・速度を決めて1鍵で開始します。\n"
      L"メニューの譜面 → 譜面プレビューで小節をドラッグして区間を選ぶこともできます。\n\n"
      L"[履歴の分析]\n"
      L"メニューのプレイ → プレイ履歴の分析で、過去のプレイのタイミング、ゲージ推移、レーン別の精度と、譜面のパターンレーダーを確認できます。\n"
      L"同じウィンドウの実力プロフィールでは、可能な難易度とパターン別の強み・弱点を確認できます。"}},
    {{L"설정 방법", L"Settings", L"設定方法"},
     {L"F1 또는 메뉴의 게임에서 설정을 엽니다. 설정 창에서 Ctrl+F로 항목을 검색할 수 있습니다.\n\n"
      L"플레이 : 게이지, 배속, 녹색 숫자, 판정, NO MINE, LEGACY NOTE, 7KEY 트레이너\n"
      L"입력 : 키 배치, 컨트롤러 (선곡에서 숫자 6으로도 열림)\n"
      L"오디오 : 출력 장치, 음량, 음량 정규화\n"
      L"화면·그래픽 : 해상도, 화면 모드, FPS, BGA\n"
      L"스킨 : F12로도 고를 수 있음\n"
      L"IR : 계정, 라이벌, 타깃\n"
      L"곡 관리 : 곡 폴더 등록, 라이브러리 필터\n\n"
      L"[채보별 플레이 옵션]\n"
      L"메뉴의 채보에서 지금 옵션을 채보마다 저장·불러오기·초기화할 수 있습니다.\n\n"
      L"[메뉴 바]\n"
      L"오른쪽 끝의 ...에서 자동 숨기기 / 고정 / 숨기기를 고릅니다.",
      L"Open settings with F1 or the Game menu. Press Ctrl+F in the settings window to search.\n\n"
      L"Play : gauge, scroll speed, green number, judgment, NO MINE, LEGACY NOTE, 7KEY trainer\n"
      L"Input : key bindings, controller (also number 6 on song select)\n"
      L"Audio : output device, volume, normalization\n"
      L"Display and graphics : resolution, screen mode, FPS, BGA\n"
      L"Skin : also F12\n"
      L"IR : account, rivals, target\n"
      L"Songs : register song folders, library filters\n\n"
      L"[Per-chart play options]\n"
      L"The Chart menu saves, loads and resets the current options for each chart.\n\n"
      L"[Menu bar]\n"
      L"The ... button at the right end chooses auto-hide, pinned or hidden.",
      L"F1またはメニューのゲームから設定を開きます。設定画面ではCtrl+Fで項目を検索できます。\n\n"
      L"プレイ : ゲージ、ハイスピード、緑数字、判定、NO MINE、LEGACY NOTE、7KEYトレーナー\n"
      L"入力 : キー配置、コントローラー（選曲で数字6でも開く）\n"
      L"オーディオ : 出力デバイス、音量、音量の正規化\n"
      L"画面・グラフィック : 解像度、画面モード、FPS、BGA\n"
      L"スキン : F12でも選択可\n"
      L"IR : アカウント、ライバル、ターゲット\n"
      L"曲管理 : 曲フォルダーの登録、ライブラリフィルター\n\n"
      L"[譜面ごとのプレイオプション]\n"
      L"メニューの譜面で、現在のオプションを譜面ごとに保存・読み込み・初期化できます。\n\n"
      L"[メニューバー]\n"
      L"右端の...で自動的に隠す / 固定 / 非表示を選びます。"}},
    {{L"곡 · 스킨 관리", L"Songs and Skins", L"曲とスキン"},
     {L"곡이나 스킨의 파일·폴더·압축 파일(ZIP, 7z, RAR, TAR)을 게임 창에 끌어다 놓으면 Songs 또는 Theme 폴더로 복사합니다.\n\n"
      L"지원 채보 : .bms .bme .bml .pms .bmson\n"
      L"지원 스킨 : Soluthm, LR2, beatoraja (.json, .luaskin)\n"
      L"모든 외부 스킨이 그대로 동작하지는 않습니다.\n\n"
      L"[도구 메뉴]\n"
      L"BMS 무결성 검사 : 재생할 수 없는 채보와 누락된 소리·그림을 찾습니다.\n"
      L"중복 채보 관리 : 내용이 같은 채보 파일을 골라 휴지통으로 보냅니다.",
      L"Drop a song or skin file, folder or archive (ZIP, 7z, RAR, TAR) on the game window to copy it into Songs or Theme.\n\n"
      L"Charts : .bms .bme .bml .pms .bmson\n"
      L"Skins : Soluthm, LR2, beatoraja (.json, .luaskin)\n"
      L"Not every third-party skin works unchanged.\n\n"
      L"[Tools menu]\n"
      L"BMS Integrity Check : finds unplayable charts and missing sounds and images.\n"
      L"Duplicate Charts : moves selected byte-identical chart files to the Recycle Bin.",
      L"曲やスキンのファイル・フォルダー・圧縮ファイル（ZIP、7z、RAR、TAR）をゲーム画面にドロップすると、SongsまたはThemeフォルダーにコピーします。\n\n"
      L"対応譜面 : .bms .bme .bml .pms .bmson\n"
      L"対応スキン : Soluthm、LR2、beatoraja（.json、.luaskin）\n"
      L"すべての外部スキンがそのまま動くわけではありません。\n\n"
      L"[ツールメニュー]\n"
      L"BMS整合性チェック : 再生できない譜面と不足している音声・画像を探します。\n"
      L"重複譜面の管理 : 内容が同じ譜面ファイルを選んでごみ箱へ移動します。"}},
    {{L"문제 해결", L"Troubleshooting", L"困ったとき"},
     {L"설정·기록 : %APPDATA%\\BmsPlayer\n"
      L"로그 : %APPDATA%\\BmsPlayer\\Logs\\soluthm.log\n"
      L"오류 보고서 : %APPDATA%\\BmsPlayer\\Crashes\n"
      L"스크린샷(F6) : 실행 파일 옆 screenshot 폴더\n\n"
      L"문제는 GitHub의 melon1q/Soluthm 이슈로 알려 주세요. 버전, 로그, 오류 보고서, 곡 이름, 화면 모드를 함께 적으면 도움이 됩니다.\n"
      L"오류 보고서와 로그는 자동으로 전송되지 않습니다.",
      L"Settings and records : %APPDATA%\\BmsPlayer\n"
      L"Log : %APPDATA%\\BmsPlayer\\Logs\\soluthm.log\n"
      L"Crash reports : %APPDATA%\\BmsPlayer\\Crashes\n"
      L"Screenshots (F6) : the screenshot folder next to the program\n\n"
      L"Report problems in the issues of melon1q/Soluthm on GitHub, with the version, log, crash report, song name and screen mode.\n"
      L"Logs and crash reports are never sent automatically.",
      L"設定・記録 : %APPDATA%\\BmsPlayer\n"
      L"ログ : %APPDATA%\\BmsPlayer\\Logs\\soluthm.log\n"
      L"エラーレポート : %APPDATA%\\BmsPlayer\\Crashes\n"
      L"スクリーンショット（F6） : 実行ファイル横のscreenshotフォルダー\n\n"
      L"不具合はGitHubのmelon1q/SoluthmのIssueに、バージョン・ログ・エラーレポート・曲名・画面モードを添えて報告してください。\n"
      L"ログとエラーレポートが自動送信されることはありません。"}},
}};

// What ships in the program. Keep it in step with tools/Package.ps1 and Assets/Fonts.
constexpr const wchar_t* helpOpenSource =
    L"RmlUi — MIT\n"
    L"robin_hood, itlib (RmlUi) — MIT\n"
    L"FreeType — FreeType License / GPL v2\n"
    L"Lua — MIT\n"
    L"AMD FidelityFX Super Resolution 1.0 — MIT\n"
    L"PL_MPEG — MIT\n"
    L"Signalsmith Stretch, Signalsmith Linear — MIT\n"
    L"stb_vorbis — MIT / Public Domain\n"
    L"zlib — zlib License\n"
    L"NVIDIA NVAPI — MIT\n"
    L"Steinberg ASIO SDK — GPL v3\n"
    L"beatoraja (ported code) — GPL v3\n"
    L"Michroma, Oxanium fonts — SIL Open Font License 1.1";

HICON gHelpIcon{};
HFONT gHelpNameFont{};
bool gHelpAbout{};

int helpAboutHeaderHeight() { return ui(120); }

// EDIT controls want CR LF.
std::wstring helpLines(std::wstring_view text) {
    std::wstring result;
    for (const wchar_t character : text) {
        if (character == L'\n') result += L'\r';
        result += character;
    }
    return result;
}

// The children have the keyboard, and no dialog manager runs for this window: Esc, Tab and Enter are here.
LRESULT CALLBACK helpChildProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    if (message == WM_KEYDOWN && wParam == VK_TAB) {
        SetFocus(GetNextDlgTabItem(gChartWindow, window, (GetKeyState(VK_SHIFT) & 0x8000) != 0));
        return 0;
    }
    if (message == WM_CHAR && wParam == VK_TAB) return 0;
    if (message == WM_KEYUP && wParam == VK_RETURN && (id == ID_HELP_CLOSE || id == ID_HELP_WEB)) {
        SendMessageW(window, BM_CLICK, 0, 0);
        return 0;
    }
    // On release, as in the chart windows.
    if (message == WM_KEYUP && wParam == VK_ESCAPE) { closeChartWindow(); return 0; }
    if (message == WM_NCDESTROY) RemoveWindowSubclass(window, helpChildProc, id);
    return DefSubclassProc(window, message, wParam, lParam);
}

LRESULT CALLBACK helpProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_COMMAND:
        if (LOWORD(wParam) == ID_HELP_CLOSE || LOWORD(wParam) == IDCANCEL) closeChartWindow();
        else if (LOWORD(wParam) == ID_HELP_WEB)
            ShellExecuteW(window, L"open", helpSourceUrl, nullptr, nullptr, SW_SHOWNORMAL);
        else if (LOWORD(wParam) == ID_HELP_TOPICS && HIWORD(wParam) == LBN_SELCHANGE) {
            const LRESULT topic = SendDlgItemMessageW(window, ID_HELP_TOPICS, LB_GETCURSEL, 0, 0);
            if (topic >= 0 && topic < static_cast<LRESULT>(helpTopics.size()))
                SetDlgItemTextW(window, ID_HELP_TEXT, helpLines(helpTopics[static_cast<std::size_t>(topic)].body.get()).c_str());
        }
        return 0;
    case WM_KEYUP:
        if (wParam == VK_ESCAPE) closeChartWindow();
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        const HDC dc = BeginPaint(window, &paint);
        if (gHelpAbout) {
            if (gHelpIcon) DrawIconEx(dc, ui(24), ui(24), gHelpIcon, ui(64), ui(64), 0, nullptr, DI_NORMAL);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, uiForeground());
            const HGDIOBJ previous = SelectObject(dc, gHelpNameFont);
            TextOutW(dc, ui(108), ui(28), L"Soluthm", 7);
            SelectObject(dc, gFont);
            SetTextColor(dc, uiMuted());
            const std::wstring version = L"v" SOLUTHM_VERSION_WTEXT;
            TextOutW(dc, ui(108), ui(70), version.c_str(), static_cast<int>(version.size()));
            SelectObject(dc, previous);
        }
        EndPaint(window, &paint);
        return 0;
    }
    case WM_CLOSE:
        closeChartWindow();
        return 0;
    case WM_DESTROY:
        gChartWindow = nullptr;
        if (gHelpIcon) DestroyIcon(gHelpIcon);
        if (gHelpNameFont) DeleteObject(gHelpNameFont);
        gHelpIcon = nullptr;
        gHelpNameFont = nullptr;
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

HWND addHelpControl(const wchar_t* type, const std::wstring& text, DWORD style, int id, int x, int y, int width, int height) {
    const HWND control = CreateWindowExW(0, type, text.c_str(), WS_CHILD | WS_VISIBLE | style, x, y, width, height,
        gChartWindow, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
    if (control) SetWindowSubclass(control, helpChildProc, static_cast<UINT_PTR>(id), 0);
    return control;
}

void openHelpGuideWindow() {
    if (gChartWindow) return;
    DpiContextScope gameDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    gHelpAbout = false;
    createChartWindow(L"SoluthmHelp", helpProc, chartUiText(L"사용 가이드"), ui(820), ui(520));
    if (!gChartWindow) return;
    RECT client{};
    GetClientRect(gChartWindow, &client); // smaller than asked on a small screen
    const int pad = ui(16), side = ui(160), button = ui(32);
    const int bottom = client.bottom - pad - button - ui(12);
    const HWND topics = addHelpControl(L"LISTBOX", L"", WS_TABSTOP | WS_BORDER | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
        ID_HELP_TOPICS, pad, pad, side, bottom - pad);
    for (const auto& topic : helpTopics)
        SendMessageW(topics, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(topic.title.get().c_str()));
    SendMessageW(topics, LB_SETCURSEL, 0, 0);
    addHelpControl(L"EDIT", helpLines(helpTopics.front().body.get()),
        WS_TABSTOP | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        ID_HELP_TEXT, pad + side + ui(12), pad, client.right - pad * 2 - side - ui(12), bottom - pad);
    addHelpControl(L"BUTTON", chartUiText(L"닫기"), WS_TABSTOP | BS_PUSHBUTTON,
        ID_HELP_CLOSE, client.right - pad - ui(96), client.bottom - pad - button, ui(96), button);
    themeUtility(gChartWindow, true);
    SetFocus(topics);
}

void openAboutWindow() {
    if (gChartWindow) return;
    DpiContextScope gameDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    gHelpAbout = true;
    createChartWindow(L"SoluthmHelp", helpProc, chartUiText(L"Soluthm 정보"), ui(520), ui(500));
    if (!gChartWindow) return;
    // app.rc names the icon by a string.
    gHelpIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), L"IDI_APP_ICON", IMAGE_ICON, ui(64), ui(64), 0));
    LOGFONTW font{};
    GetObjectW(gFont, sizeof(font), &font);
    font.lfHeight = -ui(30);
    font.lfWidth = 0;
    font.lfWeight = FW_BOLD;
    font.lfUnderline = TRUE;
    gHelpNameFont = CreateFontIndirectW(&font);

    constexpr HelpText about{
        L"Windows용 BMS 플레이어\n\nGNU GPL v3로 배포합니다.\n소스 코드: https://github.com/melon1q/Soluthm\n"
        L"라이선스 전문은 배포본의 LICENSE.txt와 Assets 폴더에 있습니다.\n\n사용한 오픈소스\n",
        L"A BMS player for Windows\n\nDistributed under the GNU GPL v3.\nSource: https://github.com/melon1q/Soluthm\n"
        L"Full license texts are in LICENSE.txt and the Assets folder of the distribution.\n\nOpen source used\n",
        L"Windows用BMSプレイヤー\n\nGNU GPL v3で配布しています。\nソースコード: https://github.com/melon1q/Soluthm\n"
        L"ライセンス全文は配布版のLICENSE.txtとAssetsフォルダーにあります。\n\n使用しているオープンソース\n"};
    RECT client{};
    GetClientRect(gChartWindow, &client);
    const int pad = ui(16), button = ui(32), header = helpAboutHeaderHeight();
    addHelpControl(L"EDIT", helpLines(about.get() + helpOpenSource),
        WS_TABSTOP | WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        ID_HELP_TEXT, pad, header, client.right - pad * 2, client.bottom - header - pad * 2 - button);
    addHelpControl(L"BUTTON", L"GitHub", WS_TABSTOP | BS_PUSHBUTTON,
        ID_HELP_WEB, pad, client.bottom - pad - button, ui(96), button);
    const HWND close = addHelpControl(L"BUTTON", chartUiText(L"닫기"), WS_TABSTOP | BS_PUSHBUTTON,
        ID_HELP_CLOSE, client.right - pad - ui(96), client.bottom - pad - button, ui(96), button);
    themeUtility(gChartWindow, true);
    SetFocus(close);
}
