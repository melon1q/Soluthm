// The rest of the game's own text in the settings window's language: status lines, message boxes, the editors and
// the messages of the loader, the parser and the audio engine. As in ChartUiText.inl the Korean text is the key and a
// text without a row stays Korean, so a changed Korean text needs its row changed too. {0}, {1}... are values.
constexpr ChartUiTranslation uiTranslations[]{
    // Song select status and labels
    {L"[Enter] 플레이   [1·3·5·7번 건반] 플레이·연습·오토·리플레이   [Q / W] 옵션   [F2] 다시 검색   [F11] IR   설정: SETTINGS 폴더", L"[Enter] Play   [Keys 1·3·5·7] Play·Practice·Auto·Replay   [Q / W] Options   [F2] Rescan   [F11] IR   Settings: SETTINGS folder",
     L"[Enter] プレイ   [1·3·5·7鍵] プレイ·練習·オート·リプレイ   [Q / W] オプション   [F2] 再検索   [F11] IR   設定: SETTINGSフォルダー"},
    {L"곡 폴더를 선택하세요.", L"Choose a song folder.", L"曲フォルダーを選択してください。"},
    {L"곡명 / 채보", L"Title / Chart", L"曲名 / 譜面"},
    {L"곡을 선택하면 상세 정보가 표시됩니다.", L"Select a song to see its details.", L"曲を選択すると詳細情報が表示されます。"},
    {L"곡 폴더를 선택하거나 기존 곡 라이브러리를 불러오세요.", L"Choose a song folder or load the existing song library.", L"曲フォルダーを選択するか、既存の曲ライブラリを読み込んでください。"},
    {L"곡을 선택하세요", L"Select a song", L"曲を選択してください"},
    {L"표시할 곡이 없습니다.", L"No songs to show.", L"表示できる曲がありません。"},
    {L"불러오는 중...", L"Loading...", L"読み込み中..."},
    {L"장르 미표기", L"No genre given", L"ジャンル表記なし"},
    {L"작곡가 미표기", L"No artist given", L"作曲者表記なし"},
    {L"미보유 채보", L"Missing chart", L"未所持の譜面"},
    {L"숨겨진 파일 보기 ({0})", L"Show Hidden Files ({0})", L"非表示ファイルを見る ({0})"},
    {L"곡 목록으로 돌아가기", L"Back to Song List", L"曲リストに戻る"},
    {L"실행 가능한 채보가 없습니다. 숨겨진 파일 보기에서 차단 이유를 확인하세요.", L"There are no playable charts. Show Hidden Files tells why.", L"プレイできる譜面がありません。「非表示ファイルを見る」で理由を確認してください。"},
    {L"곡을 선택한 뒤 → 키나 Enter로 플레이하세요. ← 는 폴더를 닫습니다.", L"Select a song and press → or Enter to play. ← closes the folder.", L"曲を選んで→キーかEnterでプレイします。←はフォルダーを閉じます。"},
    {L"리플레이 보기: 7번 건반 · 최고 기록/최근 플레이 전환: 6번 건반", L"Watch replay: key 7 · Switch best / latest play: key 6", L"リプレイを見る：7鍵 · 最高記録/最新プレイの切り替え：6鍵"},
    {L"곡 폴더: {0}", L"Song folder: {0}", L"曲フォルダー：{0}"},
    {L"(없음)", L"(none)", L"（なし）"},
    {L"즐겨찾기 (F8로 곡을 넣고 뺍니다)", L"Favorites (F8 adds or removes a song)", L"お気に入り（F8で曲を追加・削除）"},
    {L"IGNORE (LR2 스킨의 즐겨찾기 버튼으로 뺍니다)", L"IGNORE (the favorite button of an LR2 skin removes a song)", L"IGNORE（LR2スキンのお気に入りボタンで外します）"},
    {L"필터: {0}  ({1})", L"Filter: {0}  ({1})", L"フィルター：{0}  ({1})"},
    {L"같은 폴더: {0}", L"Same folder: {0}", L"同じフォルダー：{0}"},
    {L"난이도표: {0}", L"Difficulty table: {0}", L"難易度表：{0}"},
    {L"코스: {0}", L"Courses: {0}", L"コース：{0}"},
    {L"단위인정", L"CLASS", L"段位認定"},
    {L"커스텀 랜덤 조건에 맞는 채보가 없습니다.", L"No chart matches the custom random rules.", L"カスタムランダムの条件に合う譜面がありません。"},
    {L"이 폴더에는 무작위로 고를 수 있는 곡이 없습니다.", L"This folder has no song to pick at random.", L"このフォルダーにはランダムで選べる曲がありません。"},
    {L"곡 정렬: Z-A", L"Song order: Z-A", L"曲の並び順：Z-A"}, {L"곡 정렬: A-Z", L"Song order: A-Z", L"曲の並び順：A-Z"},
    {L"키 모드: {0}", L"Key mode: {0}", L"キーモード：{0}"}, {L"난이도: {0}", L"Difficulty: {0}", L"難易度：{0}"},
    {L"정렬: {0}", L"Sort: {0}", L"並び順：{0}"},
    {L"검색 해제", L"Search cleared", L"検索を解除しました"}, {L"검색: {0}", L"Search: {0}", L"検索：{0}"},
    {L"곡 검색은 LR2 선곡 스킨에서 쓸 수 있습니다.", L"Song search needs an LR2 song select skin.", L"曲の検索はLR2の選曲スキンで使えます。"},
    {L"미리보기: {0}", L"Preview: {0}", L"プレビュー：{0}"},
    {L"재생할 미리보기 음원이 없습니다.", L"There is no preview sound to play.", L"再生できるプレビュー音源がありません。"},
    {L"미리보기 음원을 준비하지 못했습니다.", L"Could not prepare the preview sound.", L"プレビュー音源を準備できませんでした。"},
    {L"스크린샷 저장: {0}", L"Screenshot saved: {0}", L"スクリーンショットを保存しました：{0}"},
    {L"스크린샷을 저장하지 못했습니다.", L"Could not save the screenshot.", L"スクリーンショットを保存できませんでした。"},
    {L"복사 완료", L"Copied", L"コピーしました"}, {L"복사 실패", L"Could not copy", L"コピーできませんでした"},
    {L"설정 저장 실패", L"Could not save the setting", L"設定を保存できませんでした"},
    {L"LN 설정 저장 실패", L"Could not save the LN setting", L"LN設定を保存できませんでした"},
    {L"빈 리플레이 슬롯", L"Empty replay slot", L"空のリプレイスロットです"},
    {L"전체화면 모드 전환을 지원하지 않아 보더리스로 표시합니다.", L"This display cannot switch to fullscreen, so borderless is used.", L"全画面モードに切り替えられないため、ボーダーレスで表示します。"},
    {L"Alt 키와 Alt 조합은 Windows 메뉴 키이므로 레인에 지정할 수 없습니다.", L"Alt and Alt shortcuts belong to Windows menus and cannot be assigned to a lane.", L"AltキーとAltの組み合わせはWindowsのメニューキーのため、レーンに割り当てられません。"},
    // Song information panel
    {L"\n일반 노트  {0}   롱노트  {1}\n채보 길이  {2}초\n\nEsc 또는 클릭으로 닫기", L"\nNotes  {0}   Long notes  {1}\nLength  {2} s\n\nEsc or a click closes this", L"\n通常ノーツ  {0}   ロングノーツ  {1}\n譜面の長さ  {2}秒\n\nEscまたはクリックで閉じる"},
    {L"곡 정보를 읽을 수 없습니다. 파일 경로와 채보를 확인하세요.", L"Could not read the song's information. Check the file and its path.", L"曲の情報を読み込めませんでした。ファイルとパスを確認してください。"},
    {L"\n\n최근 플레이 (Ctrl+Shift+번호: 리플레이)", L"\n\nLatest plays (Ctrl+Shift+number: replay)", L"\n\n最近のプレイ（Ctrl+Shift+番号：リプレイ）"},
    {L"\n(아직 없음)", L"\n(none yet)", L"\n（まだありません）"},
    {L"확인된 오류가 없습니다.", L"No errors found.", L"エラーは見つかりませんでした。"},
    {L"곡 오류 정보 — {0}", L"Song Errors — {0}", L"曲のエラー情報 — {0}"},
    {L"누락된 음원 파일 ({0}개)", L"Missing sound files ({0})", L"見つからない音源ファイル（{0}件）"},
    // Favorites
    {L"즐겨찾기 파일을 읽을 수 없어 바꾸지 않았습니다. 잠시 뒤 다시 시도하세요.", L"The favorites file cannot be read, so nothing was changed. Try again shortly.", L"お気に入りファイルを読み込めないため変更しませんでした。しばらくしてからもう一度お試しください。"},
    {L"즐겨찾기에 넣을 곡을 먼저 고르세요.", L"Select the song to add to the favorites first.", L"お気に入りに追加する曲を先に選んでください。"},
    {L"이 채보는 해시를 알 수 없어 즐겨찾기에 넣을 수 없습니다.", L"This chart has no known hash, so it cannot be a favorite.", L"この譜面はハッシュが不明なため、お気に入りに追加できません。"},
    {L"즐겨찾기에 넣었습니다: {0}", L"Added to favorites: {0}", L"お気に入りに追加しました：{0}"},
    {L"즐겨찾기에서 뺐습니다: {0}", L"Removed from favorites: {0}", L"お気に入りから外しました：{0}"},
    {L"  (favorites.txt를 저장하지 못했습니다)", L"  (could not save favorites.txt)", L"  （favorites.txtを保存できませんでした）"},
    {L"즐겨찾기: {0}", L"Favorite: {0}", L"お気に入り：{0}"},
    {L"IGNORE (목록을 다시 만들면 숨깁니다): {0}", L"IGNORE (hidden once the list is rebuilt): {0}", L"IGNORE（リストの更新後に非表示）：{0}"},
    {L"표시 해제: {0}", L"Mark cleared: {0}", L"マークを解除しました：{0}"},
    {L"  (목록 파일을 저장하지 못했습니다)", L"  (could not save the list file)", L"  （リストファイルを保存できませんでした）"},
    {L"즐겨찾기 저장 실패", L"Could not save the favorite", L"お気に入りを保存できませんでした"},
    {L"즐겨찾기 추가", L"Added to favorites", L"お気に入りに追加しました"},
    {L"즐겨찾기 해제", L"Removed from favorites", L"お気に入りから外しました"},
    // Library
    {L"지원하는 BMS 폴더 또는 채보 파일이 아닙니다.", L"That is not a BMS folder or a supported chart file.", L"対応しているBMSフォルダーまたは譜面ファイルではありません。"},
    {L"이미 등록된 경로이거나 지원하지 않는 항목입니다.", L"The path is already registered or is not supported.", L"登録済みのパスか、対応していない項目です。"},
    {L"곡 라이브러리를 불러오고 있습니다...", L"Loading the song library...", L"曲ライブラリを読み込んでいます..."},
    {L"곡 라이브러리를 준비하고 있습니다...", L"Preparing the song library...", L"曲ライブラリを準備しています..."},
    {L"곡 폴더 복사 중... {0}%", L"Copying the song folder... {0}%", L"曲フォルダーをコピー中... {0}%"},
    {L"채보 분석 중... {0}%", L"Reading charts... {0}%", L"譜面を解析中... {0}%"},
    {L"곡 선택 화면에서 라이브러리를 관리하세요.", L"Manage the library on song select.", L"ライブラリは選曲画面で管理してください。"},
    {L"불러오기를 취소하고 있습니다...", L"Canceling...", L"読み込みをキャンセルしています..."},
    {L"불러오기를 취소했습니다.", L"Loading was canceled.", L"読み込みをキャンセルしました。"},
    {L"{0}곡 · {1}개 채보를 불러왔습니다. 분석 {2}초", L"Loaded {0} songs · {1} charts in {2} s", L"{0}曲 · {1}譜面を読み込みました。解析 {2}秒"},
    {L" · {0}개 파일을 Songs에 복사했습니다.", L" · Copied {0} files to Songs.", L" · {0}個のファイルをSongsにコピーしました。"},
    {L" · 변경 없는 {0}개 파일은 유지했습니다.", L" · Kept {0} unchanged files.", L" · 変更のない{0}個のファイルはそのままです。"},
    {L" · {0}개 항목 추가 실패: {1}", L" · Could not add {0} items: {1}", L" · {0}件を追加できませんでした：{1}"},
    {L" · 캐시 확인 중", L" · checking the cache", L" · キャッシュを確認中"},
    {L"곡 폴더를 읽지 못했습니다. 폴더 경로를 확인하세요.", L"Could not read the song folder. Check its path.", L"曲フォルダーを読み込めませんでした。パスを確認してください。"},
    {L"일부 채보 데이터를 읽지 못했습니다.", L"Some of the chart's data could not be read.", L"譜面データの一部を読み込めませんでした。"},
    {L"채보 분석 중 오류가 발생했습니다.", L"An error occurred while reading the chart.", L"譜面の解析中にエラーが発生しました。"},
    {L"게임의 Songs 폴더를 포함한 상위 폴더는 복사할 수 없습니다. 곡 폴더를 선택하세요.", L"A folder that contains the game's Songs folder cannot be copied. Choose a song folder.", L"ゲームのSongsフォルダーを含む上位フォルダーはコピーできません。曲フォルダーを選択してください。"},
    // Play records and targets
    {L"기록 백업 실패 · 저장 비활성화", L"Could not back up the records · saving is off", L"記録をバックアップできないため、保存を無効にしました"},
    {L"플레이 기록 파일을 읽지 못했습니다. 기존 기록은 그대로 두고, 파일을 읽을 수 있게 되면 새 기록과 합쳐 저장합니다.", L"Could not read the play record file. It is left as it is, and new records are merged into it once it can be read.",
     L"プレイ記録ファイルを読み込めませんでした。既存の記録はそのまま残し、読み込めるようになったら新しい記録と合わせて保存します。"},
    {L"플레이 기록을 저장하지 못했습니다.", L"Could not save the play record.", L"プレイ記録を保存できませんでした。"},
    {L"플레이 기록 파일을 읽지 못해 저장을 미뤘습니다. 다음 저장 때 다시 시도합니다.", L"The play record file could not be read, so saving was put off until the next save.", L"プレイ記録ファイルを読み込めないため、保存を保留しました。次回の保存時に再試行します。"},
    {L"G-BATTLE: 고스트 EX {0}과 대전합니다.", L"G-BATTLE: playing against a ghost of EX {0}.", L"G-BATTLE：EX {0}のゴーストと対戦します。"},
    {L"라이벌 프로필 타깃 {0}", L"Rival profile target {0}", L"ライバルプロフィールのターゲット {0}"},
    {L"라이벌 프로필({0}) 기록이 없어 로컬 타깃을 사용합니다", L"Rival profile ({0}) has no record here; using the local target", L"ライバルプロフィール（{0}）の記録がないため、ローカルターゲットを使用します"},
    {L"IR 타깃 {0}", L"IR target {0}", L"IRターゲット {0}"},
    {L"IR 타깃({0})을 받지 못해 로컬 타깃을 사용합니다", L"No answer for the IR target ({0}); using the local target", L"IRターゲット（{0}）を取得できないため、ローカルターゲットを使用します"},
    {L"오늘 통계를 초기화했습니다. 플레이 이력은 그대로 남습니다.", L"Today's statistics were reset. The play history is kept.", L"今日の統計をリセットしました。プレイ履歴はそのまま残ります。"},
    {L"플레이 이력 파일을 열 수 없어 이력 저장을 건너뜁니다", L"The play history file could not be opened, so plays are not added to it", L"プレイ履歴ファイルを開けないため、履歴を保存しません"},
    {L"이 플레이의 리플레이가 없습니다", L"This play has no replay", L"このプレイのリプレイはありません"},
    {L"라이벌 프로필 앞선 채보", L"Charts where the rival profile leads", L"ライバルプロフィールが上回っている譜面"},
    {L"오늘 기록 갱신", L"Updated today", L"今日の記録更新"}, {L"최근 7일 플레이", L"Played in the last 7 days", L"最近7日間のプレイ"},
    {L" · 오늘 {0}회 · 타건 {1} · 누적 {2}회", L" · today {0} plays · {1} notes hit · {2} plays in all", L" · 今日{0}回 · 打鍵{1} · 累計{2}回"},
    {L"평균 {0}ms · σ {1}ms · [{2}]", L"Mean {0}ms · σ {1}ms · [{2}]", L"平均 {0}ms · σ {1}ms · [{2}]"},
    {L" · 레인 {0} FAST {1} / SLOW {2}", L" · Lane {0} FAST {1} / SLOW {2}", L" · レーン{0} FAST {1} / SLOW {2}"},
    {L"최고 대비 EX {0}", L"EX {0} against the best", L"自己ベスト比 EX {0}"},
    {L"이전 플레이 대비 EX {0} · BP {1}", L"Against the last play EX {0} · BP {1}", L"前回プレイ比 EX {0} · BP {1}"},
    {L"기록 보기 · {0}  {1}", L"Records shown · {0}  {1}", L"記録の表示 · {0}  {1}"},
    {L"DB 열기 실패", L"Could not open the database", L"DBを開けませんでした"},
    {L"기록 읽기 실패 · DB 형식과 score 테이블을 확인하세요", L"Could not read the records · check the database format and its score table", L"記録を読み込めませんでした · DBの形式とscoreテーブルを確認してください"},
    {L"기존 Soluthm 기록은 유지합니다. 출처별 최고 기록을 병합합니다.\n", L"Your Soluthm records are kept. The best records of each source are merged.\n", L"既存のSoluthmの記録は維持されます。取り込み元ごとに最高記録を統合します。\n"},
    {L"제외 {0}건\n기존 가져오기 파일을 백업하고 진행할까요?", L"Skipped: {0}\nBack up the earlier import files and continue?", L"除外：{0}件\n以前の取り込みファイルをバックアップして続行しますか？"},
    {L"호환되는 기록 없음", L"No compatible records", L"互換性のある記録がありません"},
    {L"백업 실패", L"Backup failed", L"バックアップに失敗しました"}, {L"백업 경로 확인 실패", L"Could not check the backup path", L"バックアップ先を確認できませんでした"},
    {L"일부 기록 저장 실패 · 백업 확인 필요", L"Some records could not be saved · check the backup", L"一部の記録を保存できませんでした · バックアップを確認してください"},
    // Select screen options
    {L"DP 옵션: {0}", L"DP option: {0}", L"DPオプション：{0}"}, {L"1P 배치: {0}", L"1P arrange: {0}", L"1P配置：{0}"}, {L"2P 배치: {0}", L"2P arrange: {0}", L"2P配置：{0}"},
    {L"게이지: {0}", L"Gauge: {0}", L"ゲージ：{0}"}, {L"타깃: {0}", L"Target: {0}", L"ターゲット：{0}"},
    {L"BGA: 켜기", L"BGA: on", L"BGA：オン"}, {L"BGA: 끄기", L"BGA: off", L"BGA：オフ"},
    {L"자동 판정 조정: {0}", L"Auto judge adjust: {0}", L"自動判定調整：{0}"}, {L"노트 표시 타이밍: {0} ms", L"Note display timing: {0} ms", L"ノーツ表示タイミング：{0} ms"},
    {L"최고 점수", L"Best score", L"最高スコア"}, {L"최소 미스", L"Fewest misses", L"最少ミス"},
    {L"리플레이 {0}: {1}", L"Replay {0}: {1}", L"リプレイ{0}：{1}"},
    {L"FLOATING(녹색 숫자 고정)이 꺼져 있습니다", L"FLOATING (a fixed green number) is off", L"FLOATING（緑数字の固定）がオフです"},
    {L" (기록되지 않음)", L" (not recorded)", L"（記録されません）"},
    {L"리플레이 저장 완료", L"Replay saved", L"リプレイを保存しました"}, {L"저장할 리플레이가 없습니다", L"There is no replay to save", L"保存できるリプレイがありません"},
    {L"리플레이 자동 저장 실패 #{0}", L"Could not auto-save the replay #{0}", L"リプレイの自動保存に失敗しました #{0}"},
    // LR2 skin help
    {L"도움말 · {0}", L"Help · {0}", L"ヘルプ · {0}"},
    {L"플레이 옵션", L"Play Options", L"プレイオプション"},
    {L"선곡 화면", L"Song Select", L"選曲画面"},
    {L"곡 이동: 방향키, 마우스 휠, 곡 바 클릭\n플레이: Enter 또는 곡 바 더블클릭\n검색: 검색 칸을 클릭해 입력합니다. Enter는 유지, Esc는 지우기입니다.\n패널의 값은 클릭해 바꾸며, 여러 값을 넘기는 버튼은 오른쪽 클릭이 반대 방향입니다.",
     L"Move: arrow keys, mouse wheel, or a click on a song bar\nPlay: Enter, or a double click on a song bar\nSearch: click the search box and type. Enter keeps the search, Esc clears it.\nClick a value on a panel to change it; a right click steps backwards.",
     L"曲の移動：方向キー、マウスホイール、曲バーのクリック\nプレイ：Enterまたは曲バーのダブルクリック\n検索：検索欄をクリックして入力します。Enterで確定、Escで消去します。\nパネルの値はクリックで変更し、複数の値を切り替えるボタンは右クリックで逆方向に進みます。"},
    {L"게이지, 레인 배치(미러·랜덤 등), 배속, HI-SPEED FIX, 레인 커버, 오토 스크래치를 고릅니다.\n오토 스크래치를 켠 플레이는 기록을 저장하지 않습니다.",
     L"Choose the gauge, the arrange (MIRROR, RANDOM...), HI-SPEED, HI-SPEED FIX, the lane cover and auto scratch.\nA play with auto scratch on is not recorded.",
     L"ゲージ、配置（ミラー・ランダムなど）、ハイスピード、HI-SPEED FIX、レーンカバー、オートスクラッチを選びます。\nオートスクラッチを使ったプレイは記録されません。"},
    {L"시스템 옵션 · 스킨", L"System Options · Skins", L"システムオプション · スキン"},
    {L"스코어 그래프, 기본 타깃, BGA, 판정 타이밍과 자동 조정, 레인 커버, 화면 모드를 바꿉니다.\n리플레이는 최고 점수·최근·최소 미스·최대 콤보 4칸에 저장합니다.\nSKIN&SOUNDSET은 스킨 선택 화면, KEY CONFIG는 키 설정 화면을 엽니다.\n패널 안에서 바꾼 선곡 스킨은 패널을 닫을 때 적용됩니다.",
     L"Change the score graph, the default target, the BGA, the judge timing and its auto adjust, the lane cover and the screen mode.\nReplays are kept in 4 slots: best score, latest, fewest misses and longest combo.\nSKIN&SOUNDSET opens the skin select screen and KEY CONFIG the key config screen.\nA song select skin changed on the panel applies when the panel closes.",
     L"スコアグラフ、標準ターゲット、BGA、判定タイミングと自動調整、レーンカバー、画面モードを変更します。\nリプレイは最高スコア・最新・最少ミス・最大コンボの4枠に保存します。\nSKIN&SOUNDSETはスキン選択画面、KEY CONFIGはキー設定画面を開きます。\nパネルで変更した選曲スキンは、パネルを閉じたときに適用されます。"},
    {L"선택한 채보의 저장된 기록을 보여 줍니다.\n오토플레이, 연습, 리플레이, 속도를 바꾼 플레이는 기록에 남지 않습니다.",
     L"Shows the saved record of the selected chart.\nAutoplay, practice, replays and plays at another speed are not recorded.",
     L"選択した譜面の保存済み記録を表示します。\nオートプレイ、練習、リプレイ、速度を変えたプレイは記録に残りません。"},
    {L"태그 정보", L"Tag Information", L"タグ情報"},
    {L"선택한 채보의 제목, 아티스트, 장르, 레벨을 보여 줍니다. 읽기 전용이며 편집할 수 없습니다.", L"Shows the title, artist, genre and level of the selected chart. They cannot be edited.", L"選択した譜面のタイトル、アーティスト、ジャンル、レベルを表示します。編集はできません。"},
    {L"이펙터", L"Effector", L"エフェクター"},
    {L"볼륨, 7밴드 이퀄라이저, FX 1~3(종류·대상·값), PITCH를 조절합니다.\nPITCH는 다음 플레이부터 적용됩니다. FREQ와 BGM SPEED로 속도가 바뀌면 기록과 리플레이를 저장하지 않습니다.",
     L"Adjust the volumes, the 7-band equalizer, FX 1-3 (type, target, value) and PITCH.\nPITCH applies from the next play. When FREQ or BGM SPEED changes the speed, the record and the replay are not saved.",
     L"音量、7バンドイコライザー、FX 1〜3（種類・対象・値）、PITCHを調整します。\nPITCHは次のプレイから適用されます。FREQとBGM SPEEDで速度が変わると、記録とリプレイは保存されません。"},
    {L"플레이어 정보", L"Player Information", L"プレイヤー情報"},
    {L"저장된 기록을 합산한 플레이 횟수, 클리어 수, 판정 수를 보여 줍니다.", L"Shows the play, clear and judgement counts of all saved records together.", L"保存された記録を合計したプレイ回数、クリア数、判定数を表示します。"},
    // Loading and playing
    {L"음원을 미리 디코딩하고 있습니다. 파일 수에 따라 잠시 걸릴 수 있습니다.", L"Decoding the sounds. This can take a moment with many files.", L"音源を先にデコードしています。ファイル数によっては少し時間がかかります。"},
    {L"채보 분석 · 노트 배치", L"Reading the chart · arranging notes", L"譜面の解析 · ノーツの配置"}, {L"BGA 영상 열기", L"Opening the BGA video", L"BGA動画を開いています"},
    {L"키음과 배경음 디코딩", L"Decoding key sounds and BGM", L"キー音とBGMのデコード"}, {L"음량 · 피치 · 재생 속도 준비", L"Preparing volume · pitch · speed", L"音量 · ピッチ · 再生速度の準備"},
    {L"영상 첫 프레임 대기", L"Waiting for the first video frame", L"動画の最初のフレームを待機中"}, {L"스킨 · BGA 이미지와 GPU 준비", L"Preparing the skin · BGA images · GPU", L"スキン · BGA画像とGPUの準備"},
    {L"준비 완료 · 시작 대기", L"Ready · waiting to start", L"準備完了 · 開始待ち"}, {L"로딩 취소 중", L"Canceling", L"読み込みをキャンセル中"},
    {L"초", L" s", L"秒"},
    {L"ASIO 오류 · 아무 키로 공유 모드 재개", L"ASIO error · any key resumes in shared mode", L"ASIOエラー · 任意のキーで共有モードにして再開"},
    {L"출력 장치 변경 · 연결 후 아무 키로 재개", L"Output device changed · connect it, then any key resumes", L"出力デバイスが変わりました · 接続後、任意のキーで再開"},
    {L"아무 키: 이어서 재생     ESC: 중단", L"Any key: resume     ESC: quit", L"任意のキー：再開     ESC：中断"},
    {L"REPLAY  ·  기록되지 않음", L"REPLAY  ·  not recorded", L"REPLAY  ·  記録されません"},
    {L"G-BATTLE  ·  기록되지 않음", L"G-BATTLE  ·  not recorded", L"G-BATTLE  ·  記録されません"},
    {L"AUTO PLAY  ·  기록되지 않음", L"AUTO PLAY  ·  not recorded", L"AUTO PLAY  ·  記録されません"},
    {L"BATTLE  ·  기록되지 않음", L"BATTLE  ·  not recorded", L"BATTLE  ·  記録されません"},
    {L"BATTLE L-ASSIST  ·  기록되지 않음", L"BATTLE L-ASSIST  ·  not recorded", L"BATTLE L-ASSIST  ·  記録されません"},
    {L"AUTO SCRATCH  ·  기록되지 않음", L"AUTO SCRATCH  ·  not recorded", L"AUTO SCRATCH  ·  記録されません"},
    {L"LANE AUTO PLAY  ·  기록되지 않음", L"LANE AUTO PLAY  ·  not recorded", L"LANE AUTO PLAY  ·  記録されません"},
    {L"BPM GUIDE  ·  기록되지 않음", L"BPM GUIDE  ·  not recorded", L"BPM GUIDE  ·  記録されません"},
    {L"ASSIST  ·  기록되지 않음", L"ASSIST  ·  not recorded", L"ASSIST  ·  記録されません"},
    {L"ADAPTIVE RANDOM  ·  기록되지 않음", L"ADAPTIVE RANDOM  ·  not recorded", L"ADAPTIVE RANDOM  ·  記録されません"},
    {L"ADAPTIVE RANDOM · 비공식 플레이 · 로컬 스코어와 IR에 반영되지 않습니다", L"ADAPTIVE RANDOM · Unofficial play · Not counted for local scores or the IR", L"ADAPTIVE RANDOM · 非公式プレイ · ローカルスコアとIRには反映されません"},
    {L"최적화한 배치를 만들지 못해 원본 배치로 플레이했습니다", L"No optimized arrangement could be made, so the original was played", L"最適化した配置を作成できなかったため、元の配置でプレイしました"},
    {L"Ctrl+1~4 : 이 플레이의 리플레이 저장", L"Ctrl+1-4: save the replay of this play", L"Ctrl+1～4：このプレイのリプレイを保存"},
    {L"리플레이에 저장된 배치가 이 채보와 맞지 않아 재생할 수 없습니다.", L"The arrangement saved in the replay does not fit this chart, so it cannot be played.", L"リプレイに保存された配置がこの譜面と一致しないため、再生できません。"},
    {L"ADAPTIVE RANDOM이 이 패턴을 고려해 배치를 만들지 정합니다.", L"Whether ADAPTIVE RANDOM takes this pattern into account.", L"ADAPTIVE RANDOMがこのパターンを考慮するかを設定します。"},
    {L"ADAPTIVE RANDOM의 목표 · 약점 줄이기, 원본 유지와 약점 완화, 약점 연습 중에서 고릅니다.", L"What ADAPTIVE RANDOM aims for: fewer weak patterns, easing them near the original, or practicing them.", L"ADAPTIVE RANDOMの目標を、苦手を減らす、元の配置を保って緩和する、苦手を練習する、から選びます。"},
    {L"ADAPTIVE RANDOM이 배치를 바꾸는 정도입니다. 0%는 원본 배치입니다.", L"How far ADAPTIVE RANDOM changes the arrangement. 0% is the original.", L"ADAPTIVE RANDOMが配置を変える度合いです。0%は元の配置です。"},
    {L"PITCH  ·  기록되지 않음", L"PITCH  ·  not recorded", L"PITCH  ·  記録されません"},
    {L"배속: ", L"Speed: ", L"倍速："}, {L"구간: ", L"Section: ", L"区間："},
    {L"재생을 중단했습니다. 곡을 골라 다시 시작할 수 있습니다.", L"The play was stopped. Select a song to start again.", L"プレイを中断しました。曲を選ぶともう一度開始できます。"},
    {L"이 채보에는 볼 수 있는 리플레이가 없습니다.", L"This chart has no replay to watch.", L"この譜面には再生できるリプレイがありません。"},
    {L"채보가 이동되었거나 라이브러리가 연결되지 않았습니다. F2로 새로고침하세요.", L"The chart was moved or its library is not connected. Press F2 to rescan.", L"譜面が移動されたか、ライブラリが接続されていません。F2で更新してください。"},
    {L"플레이 준비에 실패했습니다.", L"Could not prepare the play.", L"プレイの準備に失敗しました。"}, {L"플레이 준비 중 오류가 발생했습니다.", L"An error occurred while preparing the play.", L"プレイの準備中にエラーが発生しました。"},
    {L"TRAINER는 DP 옵션을 끈 7KEY만 지원합니다. 설정(F1)의 플레이 페이지에서 해제하세요.", L"TRAINER works with 7KEY and the DP option off only. Turn it off on the Play page of the settings (F1).", L"TRAINERはDPオプションをオフにした7KEYのみ対応しています。設定（F1）のプレイページで解除してください。"},
    {L"키음 준비에 실패했습니다.", L"Could not prepare the key sounds.", L"キー音の準備に失敗しました。"}, {L"재생속도 준비에 실패했습니다.", L"Could not prepare the playback speed.", L"再生速度の準備に失敗しました。"},
    {L"채보나 음원 준비 중 오류가 발생했습니다.", L"An error occurred while preparing the chart or its sounds.", L"譜面または音源の準備中にエラーが発生しました。"},
    {L"시작 영상 준비 실패", L"The opening video could not be prepared", L"開始動画を準備できませんでした"},
    {L"G-BATTLE: 배틀 스킨을 불러오지 못했습니다. 스킨을 바꾸거나 DP 옵션을 끄고 플레이하세요.", L"G-BATTLE: could not load the battle skin. Change the skin, or play with the DP option off.", L"G-BATTLE：バトルスキンを読み込めませんでした。スキンを変更するか、DPオプションをオフにしてプレイしてください。"},
    {L"고스트를 저장할 때와 채보 배치가 달라 G-BATTLE을 할 수 없습니다. DP 옵션을 끄고 플레이하세요.", L"The chart differs from when the ghost was saved, so G-BATTLE is not possible. Play with the DP option off.", L"ゴーストの保存時と譜面の配置が異なるため、G-BATTLEはできません。DPオプションをオフにしてプレイしてください。"},
    {L"리플레이를 저장할 때와 채보 배치가 달라 재생할 수 없습니다.", L"The chart differs from when the replay was saved, so it cannot be played back.", L"リプレイの保存時と譜面の配置が異なるため、再生できません。"},
    {L"고스트의 저장된 결과를 재현하지 못해 G-BATTLE을 할 수 없습니다. DP 옵션을 끄고 플레이하세요.", L"The ghost does not reproduce its saved result, so G-BATTLE is not possible. Play with the DP option off.", L"ゴーストの保存時の結果を再現できないため、G-BATTLEはできません。DPオプションをオフにしてプレイしてください。"},
    {L"IR G-BATTLE: 라이벌 기록이 없습니다. 로그인과 일반 판정·기본 규칙을 확인하고 선곡에서 조회 후 다시 시도하세요.", L"IR G-BATTLE: there is no rival record. Check that you are signed in with the normal judge and the default rules, look the chart up on song select, then try again.",
     L"IR G-BATTLE：ライバルの記録がありません。ログイン状態と、通常判定・標準ルールであることを確認し、選曲画面で照会してからもう一度お試しください。"},
    {L"G-BATTLE은 5KEY·7KEY 채보만 지원합니다.", L"G-BATTLE supports 5KEY and 7KEY charts only.", L"G-BATTLEは5KEY・7KEYの譜面のみ対応しています。"},
    {L"G-BATTLE: 설정에서 LR2 {0} BATTLE 스킨을 지정해야 합니다.", L"G-BATTLE: choose an LR2 {0} BATTLE skin in the settings first.", L"G-BATTLE：設定でLR2の{0} BATTLEスキンを指定してください。"},
    {L"G-BATTLE: 이 채보의 리플레이가 아직 없어 평소대로 플레이합니다.", L"G-BATTLE: this chart has no replay yet, so it is a normal play.", L"G-BATTLE：この譜面のリプレイがまだないため、通常どおりプレイします。"},
    {L"오디오 출력을 시작하지 못했습니다", L"Could not start the audio output", L"オーディオ出力を開始できませんでした"}, {L"곡을 다시 시작하지 못했습니다", L"Could not restart the song", L"曲をやり直せませんでした"},
    {L"배속 음원을 준비하지 못했습니다", L"Could not prepare the sounds at this speed", L"倍速用の音源を準備できませんでした"},
    {L"벤치마크 반복: 선택된 곡이 바뀌어 반복을 중단했습니다.", L"Benchmark: the selected song changed, so the repeats were stopped.", L"ベンチマーク：選択中の曲が変わったため、繰り返しを中断しました。"},
    {L"오디오 장치를 열지 못했습니다. 장치를 연결한 뒤 다시 계속하세요. {0}", L"Could not open the audio device. Connect it, then resume again. {0}", L"オーディオデバイスを開けませんでした。接続してからもう一度再開してください。{0}"},
    {L"ASIO 오류 · 공유 모드로 계속합니다. {0}", L"ASIO error · continuing in shared mode. {0}", L"ASIOエラー · 共有モードで続行します。{0}"},
    {L"오디오 장치가 변경되었습니다. 아무 키나 눌러 이어서 재생하세요.", L"The audio device changed. Press any key to resume.", L"オーディオデバイスが変わりました。任意のキーを押すと再開します。"},
    {L"코스에서는 곡을 다시 시작할 수 없습니다.", L"A song cannot be restarted during a course.", L"コース中は曲をやり直せません。"},
    {L"리플레이 탐색 후 오디오를 시작하지 못했습니다. {0}", L"Could not start the audio after seeking in the replay. {0}", L"リプレイのシーク後にオーディオを開始できませんでした。{0}"},
    {L"이 오디오 장치에서는 1배속으로 계속합니다.", L"This audio device continues at normal speed.", L"このオーディオデバイスでは等倍で続行します。"},
    {L"이 오디오 장치에서 리플레이 배속을 지원하지 않습니다.", L"This audio device cannot change the replay speed.", L"このオーディオデバイスはリプレイの倍速再生に対応していません。"},
    {L"현재 목록에 재생 가능한 채보가 없습니다.", L"The current list has no playable chart.", L"現在のリストに再生できる譜面がありません。"},
    {L"채보를 해석하거나 재생할 수 없습니다.", L"The chart could not be read or played.", L"譜面を解析または再生できません。"},
    // Offsets suggested after a play
    {L"판정 시점", L"Judge Timing", L"判定タイミング"}, {L"판정 기준만 이동", L"Moves the judgement only", L"判定の基準のみ動かします"},
    {L"오디오 지연", L"Audio Latency", L"オーディオ遅延"}, {L"오디오에 맞춰 판정·노트·BGA 기준을 함께 이동", L"Moves judgement, notes and BGA together to fit the audio", L"オーディオに合わせて判定・ノーツ・BGAの基準をまとめて動かします"},
    {L"노트 표시", L"Note Display", L"ノーツ表示"}, {L"노트가 판정선에 닿는 시점만 이동", L"Moves only when notes reach the judge line", L"ノーツが判定ラインに届くタイミングのみ動かします"},
    {L"레인별 판정 시점", L"Judge Timing per Lane", L"レーン別判定タイミング"}, {L"위 레인의 판정 기준만 이동", L"Moves the judgement of the lanes above only", L"上記レーンの判定の基準のみ動かします"},
    {L"레인별 판정 자동 보정 중에는 사용할 수 없습니다", L"Not available with per-lane auto calibration", L"レーン別自動判定補正中は使用できません"},
    {L"레인마다 FAST/SLOW 경향을 따로 분석해 판정 시점을 보정합니다. 값은 직접 바꿀 수 없습니다.", L"Corrects each lane's judge timing from its own FAST/SLOW tendency. The values cannot be edited.", L"レーンごとのFAST/SLOWの傾向から判定タイミングを補正します。値は手動では変更できません。"},
    {L"보정할 오프셋을 선택하세요.", L"Choose the offset to correct.", L"補正するオフセットを選んでください。"},
    {L"이번 플레이의 FAST/SLOW 경향을 바탕으로 계산한 값입니다.", L"Worked out from the FAST/SLOW tendency of this play.", L"今回のプレイのFAST/SLOWの傾向から計算した値です。"},
    // Courses
    {L"코스 클리어: {0}  EX {1} ({2}%)  MISS {3} ({4}%)", L"Course cleared: {0}  EX {1} ({2}%)  MISS {3} ({4}%)", L"コースクリア：{0}  EX {1} ({2}%)  MISS {3} ({4}%)"},
    {L"  트로피 {0}", L"  Trophy {0}", L"  トロフィー {0}"},
    {L"코스를 중단했습니다: {0} ({1}번째 곡)", L"Course quit: {0} (song {1})", L"コースを中断しました：{0}（{1}曲目）"},
    {L"코스 실패: {0} ({1}번째 곡)", L"Course failed: {0} (song {1})", L"コース失敗：{0}（{1}曲目）"},
    {L"  [적용되지 않은 제약:{0}]", L"  [Rules not applied:{0}]", L"  [適用されなかった制約：{0}]"},
    {L"이 코스에 필요한 채보가 {0}개 없습니다 ({1}/{2}).", L"{0} charts of this course are missing ({1}/{2}).", L"このコースに必要な譜面が{0}個ありません（{1}/{2}）。"},
    {L"코스에 플레이할 수 없는 채보가 있습니다.", L"The course has a chart that cannot be played.", L"コースにプレイできない譜面があります。"},
    {L"지원하지 않는 코스 조건{0}\n코스 기록과 IR 제출 없이 진행하시겠습니까?", L"Unsupported course rules:{0}\nContinue without a course record and IR submission?", L"対応していないコース条件：{0}\nコース記録とIR送信なしで続行しますか？"},
    {L"코스의 다음 곡을 라이브러리에서 찾지 못했습니다. {0}", L"The course's next song is not in the library. {0}", L"コースの次の曲がライブラリに見つかりませんでした。{0}"},
    // Import
    {L"한 번에 최대 128개 항목을 가져올 수 있습니다.", L"Up to 128 items can be imported at once.", L"一度に取り込めるのは最大128項目です。"},
    {L"이전 가져오기가 아직 진행 중입니다.", L"The last import is still running.", L"前回の取り込みがまだ進行中です。"},
    {L"곡 선택 화면에서 곡 또는 스킨을 드롭하세요.", L"Drop songs or skins on song select.", L"曲やスキンは選曲画面でドロップしてください。"},
    {L"곡과 스킨을 가져오는 중입니다...", L"Importing songs and skins...", L"曲とスキンを取り込んでいます..."},
    {L"가져오기를 완료할 수 없습니다.", L"The import could not be finished.", L"取り込みを完了できませんでした。"}, {L"가져오기 작업을 시작할 수 없습니다.", L"The import could not be started.", L"取り込みを開始できませんでした。"},
    {L"곡 폴더 등록을 설정 파일에 저장하지 못했습니다.", L"Could not save the song folder to the settings file.", L"曲フォルダーの登録を設定ファイルに保存できませんでした。"},
    {L"Songs에 곡 패키지 {0}개, Theme에 스킨 패키지 {1}개를 가져왔습니다.", L"Imported {0} song packages into Songs and {1} skin packages into Theme.", L"Songsに曲パッケージ{0}個、Themeにスキンパッケージ{1}個を取り込みました。"},
    {L"\n그 외 {0}개 오류", L"\nand {0} more errors", L"\nほか{0}件のエラー"},
    {L"가져오기를 취소했습니다.", L"The import was canceled.", L"取り込みをキャンセルしました。"}, {L"파일을 읽을 수 없거나 링크가 포함되어 있습니다.", L"A file could not be read or a link is included.", L"ファイルを読み込めないか、リンクが含まれています。"},
    {L"Windows 압축 해제 도구를 찾을 수 없습니다.", L"The Windows archive tool was not found.", L"Windowsの展開ツールが見つかりません。"}, {L"압축 파일 검사에 필요한 파이프를 열 수 없습니다.", L"Could not open the pipe for checking the archive.", L"圧縮ファイルの検査に必要なパイプを開けません。"},
    {L"압축 해제 도구를 준비할 수 없습니다.", L"Could not prepare the archive tool.", L"展開ツールを準備できません。"}, {L"Windows tar.exe를 실행할 수 없습니다.", L"Could not run the Windows tar.exe.", L"Windowsのtar.exeを実行できません。"},
    {L"압축 해제 도구의 출력을 읽을 수 없습니다.", L"Could not read the archive tool's output.", L"展開ツールの出力を読み取れません。"}, {L"압축 파일 목록이 너무 큽니다.", L"The archive's file list is too large.", L"圧縮ファイルの一覧が大きすぎます。"},
    {L"압축 파일을 읽거나 해제할 수 없습니다. 파일 형식, 암호 설정 또는 남은 공간을 확인하세요.", L"The archive could not be read or extracted. Check its format, a password and the free space.", L"圧縮ファイルを読み込みまたは展開できません。形式、パスワードの有無、空き容量を確認してください。"},
    {L"압축 파일 목록을 확인할 수 없습니다.", L"Could not check the archive's file list.", L"圧縮ファイルの一覧を確認できません。"}, {L"압축 파일의 항목 수가 너무 많습니다.", L"The archive has too many entries.", L"圧縮ファイルの項目数が多すぎます。"},
    {L"압축 파일에 사용할 수 없는 경로가 있습니다.", L"The archive has a path that cannot be used.", L"圧縮ファイルに使用できないパスがあります。"}, {L"압축 파일에 일반 파일이나 폴더 이외의 항목이 있습니다.", L"The archive has entries other than files and folders.", L"圧縮ファイルにファイルとフォルダー以外の項目があります。"},
    {L"압축 해제 크기가 4 GiB를 초과합니다.", L"The archive is larger than 4 GiB when extracted.", L"展開後のサイズが4 GiBを超えています。"}, {L"비어 있는 압축 파일입니다.", L"The archive is empty.", L"圧縮ファイルが空です。"},
    {L"압축 파일을 열 수 없습니다.", L"Could not open the archive.", L"圧縮ファイルを開けません。"}, {L"압축 파일이 4 GiB를 초과합니다.", L"The archive is larger than 4 GiB.", L"圧縮ファイルが4 GiBを超えています。"},
    {L"가져올 항목 수 또는 폴더 깊이가 한도를 초과합니다.", L"There are too many items or folder levels to import.", L"取り込む項目数またはフォルダーの深さが上限を超えています。"}, {L"압축 파일에 하드 링크가 포함되어 있습니다.", L"The archive contains hard links.", L"圧縮ファイルにハードリンクが含まれています。"},
    {L"가져올 파일의 합계가 4 GiB를 초과합니다.", L"The files to import are larger than 4 GiB in all.", L"取り込むファイルの合計が4 GiBを超えています。"}, {L"곡과 스킨을 각각의 폴더에 나눠서 가져오세요.", L"Put songs and skins into separate folders and import them again.", L"曲とスキンを別々のフォルダーに分けて取り込んでください。"},
    {L"같은 이름의 폴더가 너무 많습니다.", L"There are too many folders with the same name.", L"同じ名前のフォルダーが多すぎます。"}, {L"지원하는 곡, 스킨 또는 압축 파일이 아닙니다.", L"Not a supported song, skin or archive.", L"対応している曲、スキン、圧縮ファイルではありません。"},
    {L"Songs 또는 Theme을 포함한 폴더는 복사할 수 없습니다.", L"A folder that contains Songs or Theme cannot be copied.", L"SongsまたはThemeを含むフォルダーはコピーできません。"}, {L"임시 폴더 이름을 만들 수 없습니다.", L"Could not make a name for the temporary folder.", L"一時フォルダーの名前を作成できません。"},
    {L"임시 폴더를 만들 수 없습니다.", L"Could not create the temporary folder.", L"一時フォルダーを作成できません。"}, {L"곡 채보나 스킨 파일이 없습니다.", L"There is no chart or skin file.", L"譜面またはスキンのファイルがありません。"},
    {L"파일을 복사하거나 저장할 수 없습니다. 경로와 쓰기 권한을 확인하세요.", L"The file could not be copied or saved. Check the path and the write permission.", L"ファイルをコピーまたは保存できません。パスと書き込み権限を確認してください。"},
    // Choosing songs
    {L"곡 폴더 여러 개 선택 (Ctrl / Shift) — 아래에서 채보 파일 선택으로 전환 가능", L"Choose song folders (Ctrl / Shift for several) — chart files can be chosen with the button below", L"曲フォルダーを選択（Ctrl / Shiftで複数） — 下のボタンで譜面ファイルの選択に切り替えられます"},
    {L"채보 파일 여러 개 선택 (Ctrl / Shift) — 채보가 있는 폴더를 복사 없이 등록합니다", L"Choose chart files (Ctrl / Shift for several) — their folders are registered without copying", L"譜面ファイルを選択（Ctrl / Shiftで複数） — 譜面のあるフォルダーをコピーせずに登録します"},
    {L"가져오기", L"Import", L"取り込む"}, {L"곡 추가", L"Add Songs", L"曲を追加"}, {L"BMS 채보 (*.bms;*.bme;*.bml;*.pms;*.bmson;*.mbm)", L"BMS charts (*.bms;*.bme;*.bml;*.pms;*.bmson;*.mbm)", L"BMS譜面 (*.bms;*.bme;*.bml;*.pms;*.bmson;*.mbm)"},
    {L"곡 · 스킨 · 압축 파일", L"Songs · skins · archives", L"曲 · スキン · 圧縮ファイル"}, {L"모든 파일", L"All files", L"すべてのファイル"},
    {L"파일 선택...", L"Choose Files...", L"ファイルを選択..."}, {L"채보 파일 선택...", L"Choose Chart Files...", L"譜面ファイルを選択..."}, {L"폴더 선택...", L"Choose Folders...", L"フォルダーを選択..."},
    {L"음악(BGM) 폴더 선택 — select / decide", L"Choose the music (BGM) folder — select / decide", L"音楽（BGM）フォルダーを選択 — select / decide"},
    {L"효과음 폴더 선택 — scratch, f-open, clear, fail …", L"Choose the sound effect folder — scratch, f-open, clear, fail …", L"効果音フォルダーを選択 — scratch, f-open, clear, fail …"},
    // Judge display and replay auto-save rules
    {L"FAST / SLOW 추가 표시 기준 (ms)", L"FAST / SLOW threshold (ms)", L"FAST / SLOW表示基準 (ms)"},
    {L"0은 추가 표시 끔. 1~500ms 이상이면 판정 범위 안에서도 표시합니다.\n표시 설정이 ‘없음’이면 항상 숨깁니다.", L"0 turns it off. From 1-500 ms on, it shows for any judgement.\nWith the display set to None it is always hidden.", L"0で追加表示オフ。1〜500ms以上のずれは判定に関係なく表示します。\n表示設定が「なし」の場合は常に非表示です。"},
    {L"리플레이 자동 저장 · 수동 슬롯의 기존 파일을 덮어씁니다.", L"Replay auto-save · Overwrites manual slots.", L"リプレイ自動保存（手動スロットも上書き）"},
    {L"슬롯 {0}", L"Slot {0}", L"スロット{0}"}, {L"EX SCORE 갱신", L"New best EX SCORE", L"EX SCORE更新"}, {L"클리어 램프 갱신", L"New best clear lamp", L"クリアランプ更新"}, {L"BP 감소", L"Fewer BP", L"BP減少"},
    {L"MAX COMBO 갱신", L"New best MAX COMBO", L"MAX COMBO更新"}, {L"하나라도 갱신", L"Any of these improves", L"いずれかを更新"},
    {L"0~500 사이의 값을 입력하세요.", L"Enter a value from 0 to 500.", L"0〜500の値を入力してください。"},
    // Course editor
    {L"[누락된 채보]", L"[missing chart]", L"[見つからない譜面]"}, {L"최대 32곡까지 추가할 수 있습니다.", L"A course can have up to 32 songs.", L"追加できるのは最大32曲です。"},
    {L"선택한 코스를 덮어쓸까요?", L"Overwrite the selected course?", L"選択したコースを上書きしますか？"}, {L"저장 실패", L"Could not save", L"保存できませんでした"}, {L"코스를 저장했습니다.", L"The course was saved.", L"コースを保存しました。"},
    {L"빈 슬롯입니다.", L"This slot is empty.", L"空のスロットです。"}, {L"코스 파일 오류", L"The course file is damaged", L"コースファイルのエラー"},
    {L"채보 검색 · 제목, 아티스트, 파일명 (최대 500개)", L"Search · title, artist, file (up to 500)", L"譜面検索 · 曲名、作曲者、ファイル名"}, {L"코스 이름", L"Course name", L"コース名"},
    {L"오른쪽으로 드래그해 추가하고 코스 안에서 끌어 순서를 바꾸세요.", L"Drag right to add, drag in the course to reorder.", L"右へドラッグで追加、コース内でドラッグして並べ替え"},
    {L"추가 →", L"Add →", L"追加 →"}, {L"제거", L"Remove", L"削除"}, {L"코스 {0}", L"Course {0}", L"コース{0}"}, {L"불러오기", L"Load", L"読み込み"}, {L"코스 시작", L"Start Course", L"コース開始"},
    {L"코스 이름을 입력하고 채보를 추가하세요.", L"Enter a course name and add charts.", L"コース名を入力して譜面を追加してください。"}, {L"누락된 채보를 교체하세요.", L"Replace the missing charts first.", L"見つからない譜面を差し替えてください。"},
    // Controller settings
    {L"컨트롤러 설정", L"Controller Settings", L"コントローラー設定"}, {L"자동: 첫 번째 연결 장치", L"Auto: the first connected device", L"自動：最初に接続されたデバイス"},
    {L"저장된 장치 (현재 연결 안 됨)", L"Saved device (not connected)", L"保存済みのデバイス（未接続）"}, {L"게임 컨트롤러 입력 사용", L"Use game controller input", L"ゲームコントローラー入力を使用"},
    {L"장치", L"Device", L"デバイス"}, {L"건반 ", L"Key ", L"鍵盤 "}, {L"스크래치 A (시계)", L"Scratch A (clockwise)", L"スクラッチA（時計回り）"}, {L"스크래치 B (반시계)", L"Scratch B (counter-CW)", L"スクラッチB（反時計）"},
    {L"사용 안 함", L"Not used", L"使用しない"}, {L"버튼 ", L"Button ", L"ボタン "}, {L"2P 건반 ", L"2P Key ", L"2P 鍵盤 "}, {L"2P 스크래치 버튼 1", L"2P Scratch Button 1", L"2P スクラッチボタン1"}, {L"2P 스크래치 버튼 2", L"2P Scratch Button 2", L"2P スクラッチボタン2"},
    {L"턴테이블 축 방향 반대로", L"Reverse the turntable axis", L"ターンテーブルの軸を逆にする"}, {L"턴테이블 축", L"Turntable Axis", L"ターンテーブルの軸"}, {L"축 동작", L"Axis Type", L"軸の動作"},
    {L"버튼만 사용", L"Buttons only", L"ボタンのみ"}, {L"턴테이블 회전축", L"Turntable (rotary)", L"ターンテーブル回転軸"}, {L"중앙 복귀 축", L"Returns to center", L"中央復帰軸"},
    {L"축 감도 (1~8192)", L"Axis Sensitivity (1-8192)", L"軸の感度 (1〜8192)"}, {L"스크래치 유지 (20~250ms)", L"Scratch Hold (20-250 ms)", L"スクラッチ保持 (20〜250ms)"},
    {L"입력 확인: 아래에서 연결 상태, 버튼 번호, 축 값을 확인하세요.", L"Input check: the connection, button numbers and axis values appear below.", L"入力確認：接続状態、ボタン番号、軸の値を下で確認してください。"}, {L"장치를 확인하는 중...", L"Checking the device...", L"デバイスを確認中..."},
    {L"IIDX 컨트롤러: 게임패드/HID 모드에서 건반과 축을 맞춰 주세요.", L"IIDX controllers: use the gamepad/HID mode, then set the keys and the axis.", L"IIDXコントローラー：ゲームパッド/HIDモードで鍵盤と軸を設定してください。"},
    {L"키보드 모드는 기존 키 배치 설정을 사용합니다. 2P 버튼은 DP(10K/14K)와 PMS 7~9번 키에 사용됩니다.", L"The keyboard mode uses the normal key bindings. 2P buttons are for DP (10K/14K) and PMS keys 7-9.", L"キーボードモードは通常のキー割り当てを使います。2PのボタンはDP（10K/14K）とPMSの7〜9番キーに使われます。"},
    {L"축 감도와 유지시간을 표시된 범위로 입력해 주세요.", L"Enter an axis sensitivity and a hold time within the ranges shown.", L"軸の感度と保持時間は表示された範囲で入力してください。"}, {L"컨트롤러 설정을 저장하지 못했습니다.", L"Could not save the controller settings.", L"コントローラー設定を保存できませんでした。"},
    {L"연결됨  |  눌린 버튼: ", L"Connected  |  Pressed: ", L"接続済み  |  押されたボタン："}, {L"연결된 장치를 찾지 못했습니다. 케이블과 컨트롤러 모드를 확인하세요.", L"No connected device was found. Check the cable and the controller's mode.", L"接続されたデバイスが見つかりません。ケーブルとコントローラーのモードを確認してください。"},
    {L"\r\n축: ", L"\r\nAxes: ", L"\r\n軸："},
    // Internet ranking window
    {L"Soluthm 인터넷 랭킹", L"Soluthm Internet Ranking", L"Soluthm インターネットランキング"}, {L"계정 이름", L"Account Name", L"アカウント名"}, {L"비밀번호 / v1 토큰", L"Password / v1 token", L"パスワード / Token"},
    {L"EX SCORE  /  정확도 점수  /  램프  /  콤보", L"EX SCORE  /  Accuracy Score  /  Lamp  /  Combo", L"EX SCORE  /  精度スコア  /  ランプ  /  コンボ"}, {L"순위", L"Ranking", L"順位"}, {L"이번 결과 제출", L"Submit Result", L"今回の結果を送信"},
    {L"라이벌 비교", L"Compare Rivals", L"ライバル比較"}, {L"라이벌 이름", L"Rival Name", L"ライバル名"},
    {L"미등록 채보를 제출하면 채보 파일을 보내 해시만 확인합니다 (저장 안 함)", L"For an unregistered chart its file is sent to check the hash only (it is not kept)", L"未登録の譜面を送信すると、譜面ファイルを送ってハッシュのみ確認します（保存しません）"},
    {L"{0}위   /   {1}", L"#{0}   /   {1}", L"{0}位   /   {1}"}, {L" · {0}위", L" · #{0}", L" · {0}位"}, {L" · 제출됨", L" · Submitted", L" · 送信済み"},
    {L"내 최고 기록", L"My best", L"自己ベスト"}, {L"내 기록  {0}", L"My record  {0}", L"自分の記録  {0}"},
    {L"이번 결과  EX {0}   /   정확도 {1}", L"This result  EX {0}   /   Accuracy {1}", L"今回の結果  EX {0}   /   精度 {1}"}, {L"이 결과는 IR에 제출할 수 없습니다.", L"This result cannot be submitted to the IR.", L"この結果はIRに送信できません。"},
    {L"저장한 비밀번호를 지웠습니다.", L"The saved password was removed.", L"保存したパスワードを削除しました。"},
    {L"채보를 자동 등록하고 제출했습니다. 내 최고 기록을 표시합니다.", L"The chart was registered and the result submitted. Your best record is shown.", L"譜面を自動登録して送信しました。自己ベストを表示します。"}, {L"제출했습니다. 내 최고 기록을 표시합니다.", L"Submitted. Your best record is shown.", L"送信しました。自己ベストを表示します。"},
    {L"이 채보의 최근 플레이를 표시합니다 (UTC).", L"Your latest plays of this chart (UTC).", L"この譜面の最近のプレイを表示します（UTC）。"}, {L"이 채보의 라이벌 최고 기록을 표시합니다.", L"Your rivals' best records on this chart.", L"この譜面のライバルの自己ベストを表示します。"},
    {L"완료했습니다.", L"Done.", L"完了しました。"}, {L"아직 등록된 기록이 없습니다.", L"There are no records yet.", L"まだ登録された記録がありません。"}, {L"상위 20명을 표시합니다.", L"The top 20 are shown.", L"上位20人を表示します。"},
    {L"순위를 볼 채보를 선택하세요.", L"Select a chart to see its ranking.", L"ランキングを見る譜面を選択してください。"}, {L"BATTLE 플레이는 IR 대상이 아닙니다.", L"BATTLE plays are not part of the IR.", L"BATTLEプレイはIRの対象外です。"}, {L"IR 창을 열지 못했습니다.", L"Could not open the IR window.", L"IRウィンドウを開けませんでした。"},
    {L"이 채보의 IR 식별 정보를 확인할 수 없습니다.", L"This chart cannot be identified for the IR.", L"この譜面のIR識別情報を確認できません。"}, {L"채보 파일을 읽지 못했습니다.", L"Could not read the chart file.", L"譜面ファイルを読み込めませんでした。"},
    {L"BMS-IR과 BMS Search에도 없는 채보라 자동 등록할 수 없습니다. 운영자에게 등록을 요청하세요.", L"BMS-IR and BMS Search do not know this chart, so it cannot be registered automatically. Ask the operator.", L"BMS-IRとBMS Searchにもない譜面のため、自動登録できません。運営者に登録を依頼してください。"},
    {L"BMS-IR·BMS Search의 노트 수와 달라 자동 등록할 수 없습니다. 운영자에게 등록을 요청하세요.", L"The note count differs from BMS-IR and BMS Search, so it cannot be registered automatically. Ask the operator.", L"BMS-IR・BMS Searchのノーツ数と異なるため、自動登録できません。運営者に登録を依頼してください。"},
    {L"서버에 등록된 노트 수와 달라 등록할 수 없습니다.", L"The note count differs from the one on the server, so it cannot be registered.", L"サーバーに登録されたノーツ数と異なるため、登録できません。"}, {L"채보 파일이 커서 자동 등록할 수 없습니다. 운영자에게 등록을 요청하세요.", L"The chart file is too large to register automatically. Ask the operator.", L"譜面ファイルが大きいため、自動登録できません。運営者に登録を依頼してください。"},
    {L"채보 파일이 플레이한 파일과 다릅니다.", L"The chart file is not the one that was played.", L"譜面ファイルがプレイしたファイルと異なります。"}, {L"BMS-IR과 BMS Search에서 채보 정보를 확인하지 못했습니다. 잠시 후 다시 시도하세요.", L"Could not look the chart up on BMS-IR and BMS Search. Try again later.", L"BMS-IRとBMS Searchで譜面情報を確認できませんでした。しばらくしてからもう一度お試しください。"},
    {L"오늘 자동 등록 한도에 도달했습니다. 내일 다시 시도하세요.", L"Today's limit for automatic registration was reached. Try again tomorrow.", L"今日の自動登録の上限に達しました。明日もう一度お試しください。"}, {L"서버가 자동 등록을 쓸 수 없는 상태입니다. 운영자에게 등록을 요청하세요.", L"The server cannot register charts automatically now. Ask the operator.", L"サーバーで自動登録を利用できません。運営者に登録を依頼してください。"},
    // Settings search
    {L"설정 검색 · 변경 내역", L"Search Settings · Changes", L"設定の検索 · 変更履歴"}, {L"검색 결과가 없습니다.", L"Nothing found.", L"見つかりませんでした。"}, {L"변경한 항목만", L"Changed only", L"変更した項目のみ"},
    {L"선택 항목 기본값 복원", L"Restore Default", L"既定値に戻す"}, {L"설정 페이지 열기", L"Open Its Page", L"設定ページを開く"}, {L"변경 전 {0}  →  ", L"Was {0}  →  ", L"変更前 {0}  →  "}, {L"현재 {0}     기본값 {1}", L"Now {0}     Default {1}", L"現在 {0}     既定値 {1}"},
    {L"\n기본값을 적용하고 저장할까요?", L"\nApply and save the default?", L"\n既定値を適用して保存しますか？"}, {L"기본값 복원", L"Restore Default", L"既定値に戻す"}, {L"설정을 변경할 수 없습니다.", L"The setting could not be changed.", L"設定を変更できません。"},
    {L"마스터 음량 · 게임 전체 소리의 크기를 조절합니다.", L"Master volume · how loud the whole game is.", L"マスター音量 · ゲーム全体の音の大きさを調整します。"}, {L"음악 음량 · 플레이 중 배경 음악의 크기를 조절합니다.", L"Music volume · how loud the background music is while playing.", L"音楽の音量 · プレイ中のBGMの大きさを調整します。"},
    {L"키음 음량 · 노트를 누를 때 재생되는 소리의 크기를 조절합니다.", L"Key sound volume · how loud the sounds of the notes you hit are.", L"キー音の音量 · ノーツを押したときの音の大きさを調整します。"}, {L"효과음 음량 · 메뉴 등 시스템 소리의 크기를 조절합니다.", L"Effect volume · how loud menu and system sounds are.", L"効果音の音量 · メニューなどのシステム音の大きさを調整します。"},
    {L"선곡 화면 배경 음악의 음량을 조절합니다.", L"How loud the song select music is.", L"選曲画面のBGMの音量を調整します。"}, {L"선곡 미리듣기 음량을 조절합니다.", L"How loud song previews are.", L"選曲時の試聴音量を調整します。"},
    {L"변속과 정지 위치를 표시합니다. 변속 곡에서는 기록이 제한됩니다.", L"Marks BPM changes and stops. Charts with BPM changes are then not fully recorded.", L"BPM変化と停止の位置を表示します。BPMが変化する曲では記録が制限されます。"},
    {L"레인 위쪽을 가려 노트가 보이는 구간을 줄입니다.", L"Covers the top of the lanes, so notes are visible for less time.", L"レーンの上側を隠し、ノーツが見える範囲を短くします。"}, {L"레인 아래쪽을 가려 판정선에 가까운 노트를 숨깁니다.", L"Covers the bottom of the lanes and hides notes near the judge line.", L"レーンの下側を隠し、判定ラインに近いノーツを見えなくします。"},
    {L"화면 해상도를 변경합니다. 자동은 창과 모니터의 기본 크기를 따릅니다.", L"Changes the resolution. Auto follows the window and the monitor.", L"画面の解像度を変更します。自動ではウィンドウとモニターの標準サイズに従います。"}, {L"창 모드, 테두리 없는 창, 전체 화면을 전환합니다.", L"Switches between windowed, borderless and fullscreen.", L"ウィンドウ、ボーダーレス、全画面を切り替えます。"},
    {L"플레이 준비 후 시작까지 3초 동안 대기합니다.", L"Waits 3 seconds before a play that is ready starts.", L"プレイの準備後、開始まで3秒待機します。"}, {L"시작 대기 중 곡의 BPM에 맞춰 안내음을 냅니다.", L"Beeps at the song's BPM during the start wait.", L"開始待機中に曲のBPMに合わせて案内音を鳴らします。"},
    {L"노트 배속을 변경합니다. 음악의 재생 속도는 유지됩니다.", L"Changes how fast notes scroll. The music keeps its speed.", L"ノーツの速度を変更します。音楽の再生速度は変わりません。"},
    {L"오디오 버퍼를 줄이면 지연을 줄일 수 있습니다. 소리가 끊기면 자동 또는 더 큰 값을 선택하세요.", L"A smaller buffer can lower the latency. If the sound breaks up, choose Auto or a larger value.", L"バッファーを小さくすると遅延を減らせます。音が途切れる場合は自動か、より大きい値を選んでください。"},
    {L"오디오 출력 장치와 재생 방식을 선택합니다. 독점 모드와 ASIO는 다른 앱 소리를 중단시킬 수 있습니다.", L"Chooses the output device and mode. Exclusive mode and ASIO can silence other apps.", L"出力デバイスと再生方式を選びます。排他モードとASIOはほかのアプリの音を止めることがあります。"},
    {L"입력 판정 시점을 조절합니다. 음악과 노트 위치는 유지됩니다.", L"Moves the judgement of your input. The music and the notes stay.", L"入力の判定タイミングを調整します。音楽とノーツの位置は変わりません。"}, {L"노트가 보이는 시점만 조절합니다.", L"Moves only when notes are seen.", L"ノーツが見えるタイミングのみ調整します。"},
    {L"오디오 출력 지연에 맞춰 플레이 기준 시각을 보정합니다.", L"Shifts the play's clock to fit the audio output latency.", L"オーディオ出力の遅延に合わせて、プレイの基準時刻を補正します。"}, {L"FAST/SLOW 경향으로 판정 보정을 제안하거나 실시간으로 적용합니다.", L"Suggests a judge correction from your FAST/SLOW tendency, or applies it as you play.", L"FAST/SLOWの傾向から判定の補正を提案、またはリアルタイムで適用します。"},
    {L"녹색 숫자 · 0은 CLASSIC, 1~2000은 BPM이 바뀌어도 노트가 보이는 시간을 맞추는 FLOATING입니다.", L"Green number · 0 is CLASSIC; 1-2000 is FLOATING, which keeps notes visible for the same time when the BPM changes.", L"緑数字 · 0はCLASSIC、1〜2000はBPMが変わってもノーツの見える時間を一定に保つFLOATINGです。"},
    {L"플레이 음량 정규화 · 곡마다 다른 소리 크기를 비슷하게 맞춥니다.", L"Normalize play volume · makes songs about equally loud.", L"プレイ音量の正規化 · 曲ごとに異なる音の大きさをそろえます。"}, {L"미리듣기 음량 정규화 · 미리듣기의 소리 크기를 비슷하게 맞춥니다.", L"Normalize preview volume · makes previews about equally loud.", L"試聴音量の正規化 · 試聴の音の大きさをそろえます。"},
    {L"지뢰 제거 · 지뢰 노트를 없앱니다. 기록은 따로 저장됩니다.", L"No mines · removes mine notes. Records are kept apart.", L"地雷の除去 · 地雷ノーツをなくします。記録は別に保存されます。"}, {L"LN 제거 · 롱노트를 일반 노트로 바꿉니다. 기록은 따로 저장됩니다.", L"No LN · turns long notes into normal notes. Records are kept apart.", L"LNの除去 · ロングノーツを通常ノーツに変えます。記録は別に保存されます。"},
    {L"다음 플레이에서 노트 레인 배치를 바꿉니다. ADAPTIVE RANDOM은 기록과 IR에 반영되지 않습니다.", L"Changes the lanes of the notes from the next play on. ADAPTIVE RANDOM does not count for records or the IR.", L"次のプレイからノーツのレーン配置を変えます。ADAPTIVE RANDOMは記録とIRに反映されません。"}, {L"플레이 중 배경 영상의 밝기를 조절합니다.", L"How bright the background video is while playing.", L"プレイ中の背景動画の明るさを調整します。"},
    {L"BGA 영상 프레임만 제한합니다. 노트 표시 FPS는 유지됩니다.", L"Limits the frames of the BGA video only. Notes keep their FPS.", L"BGA動画のフレームのみ制限します。ノーツ表示のFPSは変わりません。"}, {L"플레이 화면의 목표 프레임을 설정합니다.", L"The target frame rate of the play screen.", L"プレイ画面の目標フレームレートを設定します。"},
    {L"선곡 화면의 목표 프레임을 설정합니다.", L"The target frame rate of song select.", L"選曲画面の目標フレームレートを設定します。"}, {L"키 설정 · 컨트롤러 입력을 읽는 주기를 조절합니다.", L"Key config · how often controller input is read.", L"キー設定 · コントローラー入力を読み取る間隔を調整します。"},
    {L"FAST / SLOW를 표시할 판정 범위를 지정합니다.", L"Chooses the judgements that show FAST / SLOW.", L"FAST / SLOWを表示する判定の範囲を指定します。"}, {L"게이지 증감과 클리어 조건을 변경합니다.", L"Changes how the gauge moves and what clears a song.", L"ゲージの増減とクリア条件を変更します。"},
    {L"선곡 시 미리듣기를 켜거나 끕니다.", L"Turns song previews on or off.", L"選曲時の試聴をオン・オフします。"}, {L"기록 갱신 시 결과 화면을 자동으로 저장합니다.", L"Saves the result screen on a new record.", L"記録更新時に結果画面を自動で保存します。"},
    {L"선곡 화면에서 입력이 없을 때 프레임을 줄여 절전합니다.", L"Lowers the frame rate on song select while there is no input.", L"選曲画面で入力がないとき、フレームレートを下げて節電します。"}, {L"플레이 · 7KEY 트레이너의 고정 배치를 정하거나 마지막·리플레이 배치를 불러옵니다.", L"Play · sets a fixed 7KEY trainer arrange, or loads the last or a replay's one.", L"プレイ · 7KEYトレーナーの固定配置を決めるか、最後またはリプレイの配置を読み込みます。"},
    {L"IR · 라이벌 · 점수를 비교할 타깃을 정합니다. #1, next, best, @별칭, profile:id", L"IR · rivals · the target to compare scores with: #1, next, best, @name, profile:id", L"IR · ライバル · スコアを比べるターゲットを決めます。#1, next, best, @名前, profile:id"},
    {L"곡 관리 · 라이브러리 필터 · 검색 조건으로 목록을 거르거나 가상 폴더로 저장합니다.", L"Songs · library filter · filters the list by a search, or saves it as a virtual folder.", L"曲管理 · ライブラリフィルター · 検索条件でリストを絞り込むか、仮想フォルダーとして保存します。"},
    {L"게임 플레이 · 판정 · 노트", L"Gameplay · judge · notes", L"ゲームプレイ · 判定 · ノーツ"}, {L"화면 · 해상도 · FPS", L"Display · resolution · FPS", L"画面 · 解像度 · FPS"}, {L"오디오 · 소리 · 음량", L"Audio · sound · volume", L"オーディオ · 音 · 音量"},
    {L"곡 관리 · 곡 폴더 · 라이브러리 · 난이도표", L"Songs · folders · library · difficulty tables", L"曲管理 · 曲フォルダー · ライブラリ · 難易度表"}, {L"키 설정 · 입력", L"Key config · input", L"キー設定 · 入力"},
    {L"IR · 플레이어 · 인터넷 랭킹", L"IR · player · internet ranking", L"IR · プレイヤー · インターネットランキング"}, {L"일반 · 언어 · 테마 · 업데이트", L"General · language · theme · updates", L"一般 · 言語 · テーマ · アップデート"},
    {L"그래픽 · 렌더링 · BGA", L"Graphics · rendering · BGA", L"グラフィック · レンダリング · BGA"}, {L"고급 · 성능 · 실험적 기능", L"Advanced · performance · experimental", L"詳細 · 性能 · 実験的機能"},
    // The plain settings window, used when the usual one cannot open
    {L"SETTINGS     Ctrl+F  검색 · 기본값 복원", L"SETTINGS     Ctrl+F  Search · Restore Defaults", L"SETTINGS     Ctrl+F  検索 · 既定値に戻す"},
    {L"새 설정 화면을 열 수 없어 기존 설정을 사용합니다. {0}", L"The new settings screen could not open, so the plain one is used. {0}", L"新しい設定画面を開けないため、従来の設定を使用します。{0}"},
    {L"새 설정 화면에 오류가 있어 기존 설정으로 돌아왔습니다. {0}", L"The new settings screen had an error, so the plain one is used. {0}", L"新しい設定画面でエラーが発生したため、従来の設定に戻りました。{0}"},
    {L"기존 설정창을 사용합니다.", L"Using the plain settings window.", L"従来の設定ウィンドウを使用します。"},
    {L"기본 위치", L"Default", L"標準の位置"}, {L"위로 {0} px", L"Up {0} px", L"上へ {0} px"}, {L"아래로 {0} px", L"Down {0} px", L"下へ {0} px"},
    {L"게임플레이", L"Gameplay", L"プレイ"}, {L"사운드", L"Sound", L"サウンド"}, {L"요약", L"Summary", L"概要"}, {L"랜덤", L"Random", L"ランダム"},
    {L"프레임 목표", L"Frame Target", L"目標フレームレート"}, {L"자동 (창 기본 크기 / 모니터 {0} × {1})", L"Auto (window default / monitor {0} × {1})", L"自動（ウィンドウ標準 / モニター {0} × {1}）"},
    {L"GPU + CPU 사용", L"Use GPU + CPU", L"GPU + CPUを使用"}, {L"노트 서브픽셀 렌더링", L"Note subpixel rendering", L"ノーツのサブピクセル描画"}, {L"노트 안티앨리어싱", L"Note antialiasing", L"ノーツのアンチエイリアス"},
    {L"0% (BGA 끔)", L"0% (BGA off)", L"0%（BGAオフ）"}, {L"그루브 게이지", L"Groove Gauge", L"グルーヴゲージ"},
    {L"NORMAL/EASY: 시작 20%, 종료 80% 이상\r\nHARD: 시작 100%, 게이지 0%에서 실패", L"NORMAL/EASY: starts at 20%, clears at 80%\r\nHARD: starts at 100%, fails at 0%", L"NORMAL/EASY：開始20%、終了時80%以上\r\nHARD：開始100%、0%で失敗"},
    {L"정확도 제한", L"Accuracy Limit", L"精度制限"}, {L"기준 미만 판정 시 자동 재시작", L"Restarts on a judgement below the limit", L"基準未満の判定で自動的にやり直します"}, {L"키 배치", L"Key Bindings", L"キー割り当て"}, {L"키 배치 변경", L"Change Keys", L"キーを変更"},
    {L"외부 스킨", L"Skins", L"外部スキン"}, {L"스킨 변경은 F12 스킨 선택 화면이나 설정의 스킨 페이지에서 할 수 있습니다.", L"Change skins on the skin select screen (F12) or the Skin page of the settings.", L"スキンはF12のスキン選択画面、または設定のスキンページで変更できます。"},
    {L"볼륨", L"Volume", L"音量"}, {L"마스터 볼륨", L"Master Volume", L"マスター音量"}, {L"노래 볼륨", L"Music Volume", L"音楽の音量"}, {L"키음 볼륨", L"Key Sound Volume", L"キー音の音量"}, {L"효과음 볼륨", L"Effect Volume", L"効果音の音量"},
    {L"사운드 버퍼 (샘플 프레임)", L"Sound Buffer (sample frames)", L"サウンドバッファー（サンプルフレーム）"}, {L"게임 플레이 오디오 출력 방식", L"Gameplay Audio Output", L"プレイ中のオーディオ出力方式"},
    {L"독점 모드와 ASIO는 게임 중 지연 감소를 시도합니다. 사용할 수 없으면 공유 모드로 전환합니다.", L"Exclusive mode and ASIO try to lower the latency. When unavailable, shared mode is used.", L"排他モードとASIOは遅延の低減を試みます。使えない場合は共有モードに切り替わります。"},
    {L"곡 하이라이트 부분 미리보기", L"Preview the highlight of a song", L"曲のハイライトをプレビュー"}, {L"미리보기 음악 볼륨", L"Preview Volume", L"プレビュー音量"}, {L"Discord 활동에 화면 상태와 곡 제목 표시", L"Show the screen and the song title in the Discord activity", L"Discordのアクティビティに画面の状態と曲名を表示"},
    {L"시스템 자원 사용량", L"System Resource Usage", L"システムリソースの使用量"}, {L"시스템 자원 사용량 보기", L"Show system resource usage", L"システムリソースの使用量を表示"}, {L"CPU 성능 우선 모드", L"CPU performance mode", L"CPU性能優先モード"},
    {L"메모리 사용 상한 (총 RAM {0} GB)", L"Memory Usage Limit (total RAM {0} GB)", L"メモリ使用上限（合計RAM {0} GB）"}, {L"닫기 (Esc)", L"Close (Esc)", L"閉じる (Esc)"}, {L"메모리 사용 상한을 적용했습니다.", L"The memory limit was applied.", L"メモリ使用上限を適用しました。"},
    {L"게임 처리 스레드 우선순위를 높였습니다.", L"The game thread's priority was raised.", L"ゲーム処理スレッドの優先度を上げました。"}, {L"게임 처리 스레드 우선순위를 복원했습니다.", L"The game thread's priority was restored.", L"ゲーム処理スレッドの優先度を元に戻しました。"},
    {L"최솟값", L"Min", L"最小値"}, {L"최댓값", L"Max", L"最大値"}, {L"녹색 숫자 (0 = CLASSIC, 1 - 2000 = FLOATING)", L"Green number (0 = CLASSIC, 1 - 2000 = FLOATING)", L"緑数字 (0 = CLASSIC, 1 - 2000 = FLOATING)"},
    {L"7KEY 트레이너 / 1xx4xxx (비우면 끔)", L"7KEY trainer / 1xx4xxx (empty = off)", L"7KEYトレーナー / 1xx4xxx（空欄でオフ）"}, {L"라이브러리 필터 · 검색 조건  /  level:12  lamp:<hard  artist:xi  ln:true", L"Library filter · search  /  level:12  lamp:<hard  artist:xi  ln:true", L"ライブラリフィルター · 検索条件  /  level:12  lamp:<hard  artist:xi  ln:true"},
    {L"가상 폴더 · 폴더를 고르거나 이름을 입력하세요", L"Virtual folder · choose one or type a name", L"仮想フォルダー · フォルダーを選ぶか名前を入力してください"}, {L"타깃  /  #1, next, best, @별칭, profile:id", L"Target  /  #1, next, best, @name, profile:id", L"ターゲット  /  #1, next, best, @名前, profile:id"},
    {L"지원 화면: ", L"Screens: ", L"対応画面："}, {L"곡 선택", L"Song Select", L"選曲"}, {L"리절트", L"Result", L"リザルト"}, {L"최근 스킨 오류: {0}", L"Last skin error: {0}", L"最近のスキンエラー：{0}"},
    // Starting and closing
    {L"채보 파일을 찾을 수 없습니다. Soluthm.exe [--autoplay] \"song.bms\"", L"The chart file was not found. Soluthm.exe [--autoplay] \"song.bms\"", L"譜面ファイルが見つかりません。Soluthm.exe [--autoplay] \"song.bms\""}, {L"지원하지 않는 채보 형식입니다.", L"This chart format is not supported.", L"対応していない譜面形式です。"},
    {L"게이지 시험 옵션이 잘못되었거나 --gauge-compat-test가 없습니다.", L"A gauge test option is wrong, or --gauge-compat-test is missing.", L"ゲージテストのオプションが正しくないか、--gauge-compat-testがありません。"}, {L"Soluthm 게이지 시험", L"Soluthm Gauge Test", L"Soluthm ゲージテスト"},
    {L"게이지 호환 시험 모드입니다. 플레이 기록은 저장되지 않습니다. 채보 전용 게이지 설정이 있는 곡에는 기존 규칙이 적용됩니다.", L"This is the gauge compatibility test. Plays are not recorded. Charts with their own gauge settings keep the usual rules.", L"ゲージ互換テストモードです。プレイ記録は保存されません。譜面専用のゲージ設定がある曲には従来のルールが適用されます。"},
    {L"지난 실행에서 Soluthm이 비정상 종료되었습니다.\n오류 보고서를 다음 위치에 저장했습니다.\n\n{0}\n\n제보할 때 같은 이름의 .txt와 .dmp 파일을 함께 보내 주세요. 보고서 폴더를 열까요?", L"Soluthm crashed the last time it ran.\nAn error report was saved here:\n\n{0}\n\nWhen you report it, please send the .txt and .dmp files of that name together. Open the report folder?",
     L"前回の実行中にSoluthmが異常終了しました。\nエラーレポートを次の場所に保存しました。\n\n{0}\n\n報告の際は、同じ名前の.txtと.dmpファイルを一緒にお送りください。レポートのフォルダーを開きますか？"},
    {L"Soluthm이 이미 실행 중이거나 설정/캐시 작업이 진행 중입니다.", L"Soluthm is already running, or its settings or cache are being changed.", L"Soluthmがすでに起動しているか、設定/キャッシュの処理が進行中です。"}, {L"Windows Media Foundation을 초기화하지 못했습니다.", L"Could not initialize Windows Media Foundation.", L"Windows Media Foundationを初期化できませんでした。"},
    {L"Soluthm는 LR2 스킨이 필요합니다.\nAssets\\Skins에 LR2 스킨 파일을 넣어주세요", L"Soluthm needs an LR2 skin.\nPut the files of an LR2 skin into Assets\\Skins", L"SoluthmにはLR2スキンが必要です。\nAssets\\SkinsにLR2スキンのファイルを入れてください"}, {L"다시 검색 (F5)", L"Search Again (F5)", L"再検索 (F5)"},
    {L"Soluthm를 종료하시겠습니까?", L"Quit Soluthm?", L"Soluthmを終了しますか？"}, {L"종료 확인", L"Quit", L"終了の確認"},
    {L"현재 키 배치: ", L"Current keys: ", L"現在のキー割り当て："},
    {L"\r\n설정창에서 키 배치, 판정선 위치, 기본 배속, 레인 투명도, 레인 커버, 레인 구분선, BGA 밝기, 기어 위치, DirectComposition, 레인별 노트 색상, 60 / 144 / 240 / 400 FPS 또는 무제한을 변경합니다. 판정선 위치는 미리보기를 보며 조절할 수 있습니다.\r\n\r\n곡 선택: ↑↓·스크래치 이동 / Enter·→ 열기·플레이 / ← 폴더 닫기\r\n곡에서 1·3·5·7번 건반: 플레이·연습·오토플레이·리플레이 (2·4번: 폴더 닫기, 6번: 리플레이 최고·최근 전환)\r\nQ(START) 누른 채 건반: 배치·게이지·HI-SPEED FIX, 스크래치: 타깃 / Q+W(또는 5): BGA·자동 판정·표시 타이밍\r\n숫자 0 검색 / 1 키 모드 / 2 정렬 / 6 키 설정 / 8 같은 폴더 / 9 채보 오류\r\nF1 설정 열기 / F2 다시 검색 / F3 리소스 표시 / F4 전체화면 / F8 즐겨찾기 / F12 스킨 선택 / Esc 길게: 종료\r\n플레이: Q+홀수·짝수 건반 배속, Q+스크래치·↑↓·휠 레인 커버, Q 두 번 커버 켜기·끄기, Esc 또는 Q+W 1초 중단\r\n결과: 건반·Enter 확인, 5·7번을 누른 채 나가면 새 배치·같은 배치로 다시 시작\r\n\r\n노트 입력은 ±150ms에서 PERFECT / GREAT / GOOD로 표시하고, 놓친 노트는 MISS로 표시합니다. 실제 화면의 표시 빈도는 Windows 디스플레이 설정의 모니터 주사율에도 영향을 받습니다.",
     L"\r\nThe settings change the keys, the judge line position, the default speed, lane opacity, lane cover, lane separators, BGA brightness, gear position, DirectComposition, the note color of each lane, and 60 / 144 / 240 / 400 FPS or unlimited. The judge line can be moved while watching the preview.\r\n\r\nSong select: ↑↓ or scratch moves / Enter or → opens and plays / ← closes the folder\r\nKeys 1, 3, 5, 7 on a song: play, practice, autoplay, replay (2, 4: close the folder, 6: best or latest replay)\r\nHold Q (START) with keys: arrange, gauge, HI-SPEED FIX; with scratch: target / Q+W (or 5): BGA, auto judge, display timing\r\nNumbers: 0 search / 1 key mode / 2 sort / 6 key config / 8 same folder / 9 chart errors\r\nF1 settings / F2 rescan / F3 resource display / F4 fullscreen / F8 favorite / F12 skin select / hold Esc: quit\r\nPlaying: Q + odd or even keys change the speed, Q + scratch, ↑↓ or the wheel the lane cover, Q twice turns the cover on or off, Esc or Q+W for 1 second quits\r\nResult: keys or Enter confirm; leaving with 5 or 7 held restarts with a new or the same arrange\r\n\r\nInput within ±150ms shows PERFECT / GREAT / GOOD, and a missed note shows MISS. How often the screen really updates also depends on the refresh rate in the Windows display settings.",
     L"\r\n設定では、キー割り当て、判定ラインの位置、標準の倍速、レーンの不透明度、レーンカバー、レーンの区切り線、BGAの明るさ、ギアの位置、DirectComposition、レーンごとのノーツの色、60 / 144 / 240 / 400 FPSまたは無制限を変更できます。判定ラインの位置はプレビューを見ながら調整できます。\r\n\r\n選曲：↑↓・スクラッチで移動 / Enter・→で開く・プレイ / ←でフォルダーを閉じる\r\n曲で1・3・5・7鍵：プレイ・練習・オートプレイ・リプレイ（2・4鍵：フォルダーを閉じる、6鍵：最高・最新リプレイの切り替え）\r\nQ（START）を押しながら鍵盤：配置・ゲージ・HI-SPEED FIX、スクラッチ：ターゲット / Q+W（または5）：BGA・自動判定・表示タイミング\r\n数字 0 検索 / 1 キーモード / 2 並び順 / 6 キー設定 / 8 同じフォルダー / 9 譜面のエラー\r\nF1 設定 / F2 再検索 / F3 リソース表示 / F4 全画面 / F8 お気に入り / F12 スキン選択 / Esc長押し：終了\r\nプレイ中：Q+奇数・偶数の鍵盤で倍速、Q+スクラッチ・↑↓・ホイールでレーンカバー、Qを2回でカバーのオン・オフ、EscまたはQ+Wを1秒で中断\r\nリザルト：鍵盤・Enterで確認、5・7鍵を押したまま出ると新しい配置・同じ配置でやり直し\r\n\r\nノーツの入力は±150msでPERFECT / GREAT / GOODと表示し、逃したノーツはMISSと表示します。実際の画面の更新頻度は、Windowsのディスプレイ設定のリフレッシュレートにも影響されます。"},
    // Charts and sounds (the loader, the parsers and the audio engine)
    {L"파일을 열 수 없습니다.", L"The file could not be opened.", L"ファイルを開けません。"}, {L"파일을 읽을 수 없음", L"The file could not be read", L"ファイルを読み込めません"},
    {L"마디 길이 데이터가 잘못되었습니다.", L"the measure length is wrong.", L"小節の長さのデータが正しくありません。"}, {L"오브젝트 데이터 길이가 짝수가 아닙니다.", L"the object data does not have an even length.", L"オブジェクトデータの長さが偶数ではありません。"},
    {L"잘못된 #RANK (0~3 정수만 지원), 이전 유효값을 유지합니다.", L"wrong #RANK (only 0-3), the last valid value is kept.", L"#RANKが正しくありません（0〜3の整数のみ）。直前の有効な値を使います。"}, {L"잘못된 #BASE 값입니다.", L"Wrong #BASE value.", L"#BASEの値が正しくありません。"},
    {L"잘못된 ARGB 값", L"Wrong ARGB value", L"ARGBの値が正しくありません"}, {L"잘못된 EXBMP 값", L"Wrong EXBMP value", L"EXBMPの値が正しくありません"}, {L"잘못된 SWBGA 값", L"Wrong SWBGA value", L"SWBGAの値が正しくありません"},
    {L"잘못된 WAVCMD 명령입니다.", L"Wrong WAVCMD command.", L"WAVCMDのコマンドが正しくありません。"}, {L"잘못된 WAVCMD 인수입니다.", L"Wrong WAVCMD arguments.", L"WAVCMDの引数が正しくありません。"}, {L"잘못된 STP 위치입니다.", L"Wrong STP position.", L"STPの位置が正しくありません。"}, {L"잘못된 STP 인수입니다.", L"Wrong STP arguments.", L"STPの引数が正しくありません。"},
    {L"BGA 자르기 영역이 비어 있습니다.", L"A BGA crop area is empty.", L"BGAの切り抜き範囲が空です。"}, {L"LNMODE 값은 0부터 3까지여야 합니다.", L"LNMODE must be 0 to 3.", L"LNMODEの値は0〜3である必要があります。"}, {L"지원하지 않는 플레이 방식입니다.", L"This play mode is not supported.", L"対応していないプレイ方式です。"},
    {L"유효하지 않은 LNTYPE입니다.", L"Invalid LNTYPE.", L"無効なLNTYPEです。"}, {L"LNTYPE은 1 또는 2여야 합니다.", L"LNTYPE must be 1 or 2.", L"LNTYPEは1または2である必要があります。"}, {L"잘못된 직접 BPM 값입니다.", L"Wrong direct BPM value.", L"直接指定のBPMの値が正しくありません。"},
    {L"LNOBJ 종료 오브젝트 앞에 시작 노트가 없습니다.", L"An LNOBJ end has no note before it.", L"LNOBJの終端の前に始点のノーツがありません。"}, {L"롱노트 시작·종료 오브젝트 수가 맞지 않습니다.", L"The starts and ends of long notes do not match.", L"ロングノーツの始点と終点の数が合いません。"},
    {L"플레이 가능한 노트가 없습니다.", L"There are no playable notes.", L"プレイできるノーツがありません。"}, {L"호환 복구: gm_001 대신 gm_000 음원을 사용합니다.", L"Repaired: gm_000 is used in place of gm_001.", L"互換修復：gm_001の代わりにgm_000の音源を使います。"},
    {L"다른 채보의 WAV 선언으로 호환 복구했습니다.", L"Repaired with the WAV definitions of another chart.", L"ほかの譜面のWAV定義で互換修復しました。"}, {L"닫히지 않은 #IF 또는 #SWITCH 블록이 있습니다.", L"An #IF or #SWITCH block is not closed.", L"閉じられていない#IFまたは#SWITCHブロックがあります。"},
    {L"범위를 벗어난 bmson 레인", L"A bmson lane out of range", L"範囲外のbmsonレーン"}, {L"bmson 자산 또는 일부 노트를 읽지 못했습니다.", L"Some bmson files or notes could not be read.", L"bmsonのファイルまたは一部のノーツを読み込めませんでした。"}, {L"플레이 가능한 bmson 노트가 없습니다.", L"There are no playable bmson notes.", L"プレイできるbmsonのノーツがありません。"},
    {L"bmson JSON/시간/모드 정의가 올바르지 않습니다.", L"The bmson's JSON, timing or mode is not valid.", L"bmsonのJSON/時間/モードの定義が正しくありません。"},
    {L"오디오 출력을 멈춘 뒤 효과음을 바꿀 수 있습니다.", L"Sound effects can be changed once the audio output has stopped.", L"効果音はオーディオ出力を止めてから変更できます。"}, {L"채보의 음원이 전체 PCM 메모리 한도를 넘었습니다.", L"The chart's sounds exceed the PCM memory limit.", L"譜面の音源がPCMメモリの上限を超えました。"},
    {L"채보의 변환 음원이 전체 PCM 메모리 한도를 넘었거나 유효하지 않습니다.", L"The chart's converted sounds exceed the PCM memory limit or are not valid.", L"譜面の変換後の音源がPCMメモリの上限を超えたか、無効です。"}, {L"배속 음원을 준비할 수 없는 상태입니다.", L"The sounds for this speed cannot be prepared now.", L"倍速用の音源を準備できない状態です。"},
    {L"채보의 배속 음원이 전체 PCM 메모리 한도를 넘었습니다.", L"The chart's sounds at this speed exceed the PCM memory limit.", L"譜面の倍速用の音源がPCMメモリの上限を超えました。"}, {L"피치를 유지하는 배속 음원 준비에 실패했습니다.", L"Could not prepare the sounds at this speed with their pitch kept.", L"ピッチを維持した倍速用の音源の準備に失敗しました。"},
    {L"재생 시작 위치 또는 재생 속도가 올바르지 않습니다.", L"The start position or the playback speed is not valid.", L"再生の開始位置または再生速度が正しくありません。"}, {L"재생할 음원이 없습니다.", L"There is no sound to play.", L"再生できる音源がありません。"}, {L"WASAPI 오디오 출력 장치를 열지 못했습니다.", L"Could not open the WASAPI output device.", L"WASAPIの出力デバイスを開けませんでした。"},
    {L"WASAPI 출력 장치를 다시 열지 못했습니다.", L"Could not open the WASAPI output device again.", L"WASAPIの出力デバイスを再度開けませんでした。"}, {L"WASAPI 오디오 버퍼를 준비하지 못했습니다.", L"Could not prepare the WASAPI buffer.", L"WASAPIのバッファーを準備できませんでした。"}, {L"WASAPI 출력 서비스를 준비하지 못했습니다.", L"Could not prepare the WASAPI output service.", L"WASAPIの出力サービスを準備できませんでした。"},
    {L"WASAPI 오디오 출력을 시작하지 못했습니다.", L"Could not start the WASAPI output.", L"WASAPIの出力を開始できませんでした。"},
};

// Messages made where uiText is out of reach, around values such as a path; a value that is itself a message is
// translated too. The first pattern that fits wins.
constexpr ChartUiTranslation uiPatterns[]{
    {L"{0}행: {1}", L"Line {0}: {1}", L"{0}行目：{1}"},
    {L"잘못된 오브젝트 ID {0}", L"wrong object ID {0}", L"オブジェクトIDが正しくありません：{0}"},
    {L"BPM 정의가 없습니다: {0}", L"BPM is not defined: {0}", L"BPMの定義がありません：{0}"}, {L"STOP 정의가 없습니다: {0}", L"STOP is not defined: {0}", L"STOPの定義がありません：{0}"},
    {L"SCROLL 정의가 없습니다: {0}", L"SCROLL is not defined: {0}", L"SCROLLの定義がありません：{0}"}, {L"SPEED 정의가 없습니다: {0}", L"SPEED is not defined: {0}", L"SPEEDの定義がありません：{0}"},
    {L"EXRANK 정의가 없습니다: {0}", L"EXRANK is not defined: {0}", L"EXRANKの定義がありません：{0}"}, {L"ARGB 정의가 없습니다: {0}", L"ARGB is not defined: {0}", L"ARGBの定義がありません：{0}"},
    {L"잘못된 조건문: {0}", L"Wrong condition: {0}", L"条件文が正しくありません：{0}"},
    {L"음원 파일을 찾을 수 없습니다: {0}", L"Sound file not found: {0}", L"音源ファイルが見つかりません：{0}"}, {L"BGA 파일을 찾을 수 없습니다: {0}", L"BGA file not found: {0}", L"BGAファイルが見つかりません：{0}"}, {L"bmson BGA 파일을 찾을 수 없습니다: {0}", L"bmson BGA file not found: {0}", L"bmsonのBGAファイルが見つかりません：{0}"},
    {L"누락된 음원 파일: {0} 외 {1}개", L"Missing sound files: {0} and {1} more", L"見つからない音源ファイル：{0} ほか{1}件"}, {L"누락된 음원 파일: {0}", L"Missing sound file: {0}", L"見つからない音源ファイル：{0}"},
    {L"정의되지 않은 음원 채널 {0}개", L"{0} undefined sound channels", L"未定義の音源チャンネル{0}個"},
    {L"디코딩할 수 없는 BGA 영상 {0}개", L"{0} BGA videos could not be decoded", L"デコードできないBGA動画{0}個"}, {L"디코딩할 수 없는 음원 {0}개", L"{0} sounds could not be decoded", L"デコードできない音源{0}個"},
    {L"복사하지 못한 파일: {0}", L"File not copied: {0}", L"コピーできなかったファイル：{0}"},
    {L"지원하지 않는 키 모드입니다: {0}", L"This key mode is not supported: {0}", L"対応していないキーモードです：{0}"}, {L"알 수 없는 OPTION 네임스페이스: {0}", L"Unknown OPTION namespace: {0}", L"不明なOPTIONの名前空間：{0}"}, {L"지원되지 않는 구형 OPTION 값: {0}", L"Unsupported old OPTION value: {0}", L"対応していない旧形式のOPTIONの値：{0}"},
    {L"OGG 음원 파일을 열 수 없습니다: {0}", L"Could not open the OGG file: {0}", L"OGGファイルを開けません：{0}"}, {L"OGG 음원 파일 크기가 유효하지 않거나 디코딩 한도를 넘었습니다: {0}", L"The OGG file's size is not valid or exceeds the decoding limit: {0}", L"OGGファイルのサイズが無効か、デコードの上限を超えています：{0}"},
    {L"OGG 음원 파일을 읽지 못했습니다: {0}", L"Could not read the OGG file: {0}", L"OGGファイルを読み込めませんでした：{0}"}, {L"OGG Vorbis 음원을 디코딩할 수 없습니다: {0}", L"Could not decode the OGG Vorbis file: {0}", L"OGG Vorbisをデコードできません：{0}"}, {L"디코딩된 OGG 음원이 메모리 한도를 넘었습니다: {0}", L"The decoded OGG file exceeds the memory limit: {0}", L"デコードしたOGG音源がメモリの上限を超えました：{0}"},
    {L"Windows Media Foundation에서 음원을 열지 못했습니다. WAV·MP3 또는 Windows Ogg 코덱 설치를 확인하세요: {0}", L"Windows Media Foundation could not open the sound. Check that it is WAV or MP3, or install the Windows Ogg codec: {0}", L"Windows Media Foundationで音源を開けませんでした。WAV・MP3であるか、WindowsのOggコーデックがインストールされているか確認してください：{0}"},
    {L"오디오 형식을 PCM으로 변환할 수 없습니다: {0}", L"Could not convert the audio to PCM: {0}", L"オーディオ形式をPCMに変換できません：{0}"}, {L"음원 디코딩 중 오류가 발생했습니다: {0}", L"An error occurred while decoding the sound: {0}", L"音源のデコード中にエラーが発生しました：{0}"},
    {L"음원 데이터를 읽을 수 없습니다: {0}", L"Could not read the sound data: {0}", L"音源データを読み込めません：{0}"}, {L"음원 버퍼를 잠글 수 없습니다: {0}", L"Could not lock the sound buffer: {0}", L"音源バッファーをロックできません：{0}"},
    {L"음원 사전 디코딩 한도(512MB)를 넘었습니다: {0}", L"The sound exceeds the decoding limit (512 MB): {0}", L"音源の事前デコードの上限（512MB）を超えました：{0}"}, {L"음원 파일에 재생할 오디오가 없습니다: {0}", L"The sound file has no audio: {0}", L"音源ファイルに再生できるオーディオがありません：{0}"},
    {L"링크 폴더의 실제 경로를 확인할 수 없습니다: {0}", L"Could not find where the linked folder leads: {0}", L"リンク先のフォルダーのパスを確認できません：{0}"}, {L"폴더 경로를 확인할 수 없습니다: {0}", L"Could not check the folder's path: {0}", L"フォルダーのパスを確認できません：{0}"},
    {L"곡 폴더를 찾을 수 없습니다: {0}", L"Song folder not found: {0}", L"曲フォルダーが見つかりません：{0}"}, {L"곡 저장 경로가 폴더가 아닙니다: {0}", L"The song destination is not a folder: {0}", L"曲の保存先がフォルダーではありません：{0}"}, {L"곡 저장 경로에 링크가 있습니다: {0}", L"The song destination contains a link: {0}", L"曲の保存先にリンクがあります：{0}"},
    {L"복사할 수 없는 파일 또는 링크가 있습니다: {0}", L"A file or link cannot be copied: {0}", L"コピーできないファイルまたはリンクがあります：{0}"}, {L"곡 복사 임시 폴더를 만들 수 없습니다: {0}", L"Could not create a temporary folder for copying: {0}", L"曲をコピーするための一時フォルダーを作成できません：{0}"},
    {L"지원하는 채보 파일 또는 곡 폴더가 아닙니다: {0}", L"Not a supported chart file or song folder: {0}", L"対応している譜面ファイルまたは曲フォルダーではありません：{0}"}, {L"Songs 폴더를 포함한 상위 폴더는 추가할 수 없습니다: {0}", L"A folder that contains the Songs folder cannot be added: {0}", L"Songsフォルダーを含む上位フォルダーは追加できません：{0}"},
    {L"곡 경로를 확인할 수 없습니다: {0}", L"Could not check the song's path: {0}", L"曲のパスを確認できません：{0}"}, {L"곡 폴더를 복사하지 못했습니다: {0}", L"Could not copy the song folder: {0}", L"曲フォルダーをコピーできませんでした：{0}"},
    {L"곡 파일을 복사하거나 읽지 못했습니다: {0}", L"Could not copy or read a song file: {0}", L"曲のファイルをコピーまたは読み込めませんでした：{0}"}, {L"파일을 복사할 수 없습니다: {0}", L"Could not copy the file: {0}", L"ファイルをコピーできません：{0}"},
};

// The row of a whole text, or the text itself. Cheap enough for text drawn every frame: one lookup, no patterns.
std::wstring_view uiRow(std::wstring_view korean) {
    const auto language = effectiveSettingsLanguage();
    if (language == SettingsLanguage::Korean) return korean;
    static const auto rows = [] {
        std::unordered_map<std::wstring_view, const ChartUiTranslation*> out;
        for (const auto& row : uiTranslations) out.emplace(row.korean, &row);
        for (const auto& row : chartUiTranslations) out.emplace(row.korean, &row);
        return out;
    }();
    const auto found = rows.find(korean);
    return found == rows.end() ? korean : language == SettingsLanguage::Japanese ? found->second->japanese : found->second->english;
}

// Fits a text to a pattern whose slots are {0}, {1}... in order, each standing for at least one character.
bool uiMatch(std::wstring_view text, std::wstring_view pattern, std::vector<std::wstring>& values) {
    for (;;) {
        const auto before = pattern.substr(0, pattern.find(L'{'));
        if (!text.starts_with(before)) return false;
        if (before.size() == pattern.size()) return text.size() == pattern.size();
        text.remove_prefix(before.size());
        pattern.remove_prefix(before.size() + 3); // "{n}"
        const auto next = pattern.substr(0, pattern.find(L'{'));
        const auto end = next.size() < pattern.size() ? text.find(next) :
            text.ends_with(next) ? text.size() - next.size() : std::wstring_view::npos;
        if (end == std::wstring_view::npos || end == 0) return false;
        values.emplace_back(text.substr(0, end));
        text.remove_prefix(end);
    }
}

// Puts the values into {0}, {1}... in one pass, so a value with braces of its own stays as it is.
std::wstring uiInsert(std::wstring_view text, std::span<const std::wstring> values) {
    std::wstring out;
    for (size_t i = 0; i < text.size(); ++i) {
        const size_t slot = i + 2 < text.size() && text[i] == L'{' && text[i + 2] == L'}' ? static_cast<size_t>(text[i + 1] - L'0') : values.size();
        if (slot < values.size()) { out += values[slot]; i += 2; }
        else out += text[i];
    }
    return out;
}

std::wstring uiFill(std::wstring_view korean, std::span<const std::wstring> values) { return uiInsert(uiRow(korean), values); }

std::wstring uiText(std::wstring_view korean) {
    if (effectiveSettingsLanguage() == SettingsLanguage::Korean ||
        std::none_of(korean.begin(), korean.end(), [](wchar_t ch) { return ch >= 0xAC00 && ch <= 0xD7A3; })) return std::wstring(korean);
    if (const auto row = uiRow(korean); row.data() != korean.data()) return std::wstring(row);
    if (const auto line = korean.find(L'\n'); line != std::wstring_view::npos) { // the lines of a list, one by one
        const auto end = line > 0 && korean[line - 1] == L'\r' ? line - 1 : line;
        return uiText(korean.substr(0, end)) + std::wstring(korean.substr(end, line + 1 - end)) + uiText(korean.substr(line + 1));
    }
    for (const auto& pattern : uiPatterns) {
        std::vector<std::wstring> values;
        if (!uiMatch(korean, pattern.korean, values)) continue;
        if (pattern.korean.starts_with(L"{0}행") && !std::all_of(values[0].begin(), values[0].end(), iswdigit)) continue; // a title
        for (auto& value : values) value = uiText(value);
        return uiInsert(effectiveSettingsLanguage() == SettingsLanguage::Japanese ? pattern.japanese : pattern.english, values);
    }
    return playerWide(settingsStatusText(playerUtf8(std::wstring(korean))));
}

// Messages joined into one line, each on its own.
std::wstring uiParts(std::wstring_view korean, std::wstring_view separator) {
    std::wstring out;
    for (;;) {
        const auto end = korean.find(separator);
        out += uiText(korean.substr(0, end));
        if (end == std::wstring_view::npos) return out;
        out += separator;
        korean.remove_prefix(end + separator.size());
    }
}

int uiMessageBox(HWND owner, std::wstring_view text, std::wstring_view caption, UINT flags) {
    return MessageBoxW(owner, uiText(text).c_str(), uiText(caption).c_str(), flags);
}
