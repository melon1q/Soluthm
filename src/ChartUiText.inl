// Text of the top menu bar and the chart windows in the settings window's language. Kept apart from
// settingsTranslations, where some of the same Korean words already stand for something else.
struct ChartUiTranslation { std::wstring_view korean, english, japanese; };
constexpr ChartUiTranslation chartUiTranslations[]{
    // Menu bar
    {L"보기", L"View", L"表示"}, {L"전체화면 전환", L"Toggle Fullscreen", L"全画面切り替え"},
    {L"FPS 표시", L"Show FPS", L"FPSを表示"}, {L"플레이 기록", L"Play History", L"プレイ履歴"},
    {L"스킨 새로고침", L"Reload Skins", L"スキンを再読み込み"},
    {L"플레이", L"Play", L"プレイ"}, {L"일반 플레이", L"Play Chart", L"通常プレイ"},
    {L"오토플레이", L"Autoplay", L"オートプレイ"}, {L"구간 연습", L"Section Practice", L"区間練習"},
    {L"랜덤 선곡", L"Select Random Chart", L"ランダム選曲"}, {L"연속 플레이", L"Continuous Play", L"連続プレイ"},
    {L"리플레이", L"Replay", L"リプレイ"}, {L"최고 EX 점수", L"Best EX Score", L"最高EXスコア"},
    {L"최근 플레이", L"Latest Play", L"最新プレイ"}, {L"최대 콤보", L"Longest Combo", L"最大コンボ"},
    {L"슬롯 1", L"Slot 1", L"スロット1"}, {L"슬롯 2", L"Slot 2", L"スロット2"},
    {L"슬롯 3", L"Slot 3", L"スロット3"}, {L"슬롯 4", L"Slot 4", L"スロット4"},
    {L"곡 · 스킨 가져오기", L"Import Songs and Skins", L"楽曲・スキンを取り込む"},
    {L"곡 경로 복사", L"Copy Chart Path", L"譜面パスをコピー"},
    {L"곡 경로 복사 완료", L"Chart path copied", L"譜面パスをコピーしました"},
    {L"곡 경로 복사 실패", L"Could not copy the chart path", L"譜面パスをコピーできませんでした"},
    {L"게임", L"Game", L"ゲーム"}, {L"파일", L"File", L"ファイル"}, {L"채보", L"Chart", L"譜面"},
    {L"빠른 설정", L"Quick Settings", L"クイック設定"}, {L"일반 설정", L"General Settings", L"一般設定"},
    {L"플레이 설정", L"Gameplay Settings", L"プレイ設定"}, {L"화면 설정", L"Display Settings", L"画面設定"},
    {L"오디오 설정", L"Audio Settings", L"オーディオ設定"}, {L"입력 설정", L"Input Settings", L"入力設定"},
    {L"스킨 설정", L"Skin Settings", L"スキン設定"}, {L"그래픽 설정", L"Graphics Settings", L"グラフィック設定"},
    {L"IR 설정", L"IR Settings", L"IR設定"}, {L"곡 관리 설정", L"Song Settings", L"曲管理設定"},
    {L"고급 설정", L"Advanced Settings", L"詳細設定"},
    {L"게임 종료", L"Quit Game", L"ゲーム終了"}, {L"자동 숨기기", L"Auto Hide", L"自動的に隠す"},
    {L"고정", L"Always Show", L"常に表示"}, {L"숨기기", L"Hide", L"非表示"},
    {L"채보 미리보기", L"Chart Preview", L"譜面プレビュー"}, {L"채보 상세 정보 보기", L"Chart Details", L"譜面の詳細情報"},
    {L"곡 폴더 열기", L"Open Song Folder", L"曲フォルダーを開く"}, {L"곡 README 열기", L"Open Song README", L"曲のREADMEを開く"},
    {L"곡 폴더를 열 수 없습니다.", L"Could not open the song folder.", L"曲フォルダーを開けませんでした。"},
    {L"곡 설명 파일을 열 수 없습니다.", L"Could not open the song's README.", L"曲のREADMEを開けませんでした。"},
    {L"채보 정보를 읽을 수 없습니다. 파일 경로와 채보를 확인하세요.", L"Could not read the chart. Check the file and its path.",
     L"譜面を読み込めませんでした。ファイルとパスを確認してください。"},
    // Chart details
    {L"채보 상세 정보", L"Chart Details", L"譜面の詳細情報"}, {L"곡", L"Song", L"曲"}, {L"제목", L"Title", L"タイトル"},
    {L"부제", L"Subtitle", L"サブタイトル"}, {L"아티스트", L"Artist", L"アーティスト"},
    {L"부아티스트", L"Subartist", L"サブアーティスト"}, {L"장르", L"Genre", L"ジャンル"}, {L"코멘트", L"Comment", L"コメント"},
    {L"키 모드", L"Key Mode", L"キーモード"}, {L"레벨", L"Level", L"レベル"}, {L"난이도", L"Difficulty", L"難易度"},
    {L"판정 랭크", L"Judge Rank", L"判定ランク"}, {L"LN 방식", L"LN Type", L"LN方式"}, {L"길이", L"Length", L"長さ"},
    {L"미지정", L"Not set", L"未指定"}, {L"(기본값)", L"(default)", L"（既定値）"},
    {L"분기 채보: 한 가지 분기 기준", L"Branching chart; figures are for one branch", L"分岐譜面（1つの分岐での値）"},
    {L"시작", L"Start", L"開始"}, {L"주 BPM", L"Main", L"メイン"}, {L"범위", L"Range", L"範囲"},
    {L"노트", L"Notes", L"ノーツ"}, {L"전체", L"Total", L"合計"}, {L"일반 / 롱", L"Normal / Long", L"通常 / ロング"},
    {L"스크래치", L"Scratch", L"スクラッチ"}, {L"롱", L"Long", L"ロング"}, {L"지뢰", L"Mines", L"地雷"},
    {L"밀도", L"Density", L"密度"}, {L"평균", L"Avg", L"平均"}, {L"최대", L"Peak", L"最大"}, {L"종반", L"End", L"終盤"},
    {L"내 기록", L"My Record", L"自己記録"}, {L"클리어", L"Clear", L"クリア"}, {L"클리어함", L"Cleared", L"クリア済み"},
    {L"미클리어", L"Not cleared", L"未クリア"}, {L"최소 BP", L"Min BP", L"最小BP"}, {L"최대 콤보", L"Max Combo", L"最大コンボ"},
    {L"플레이", L"Plays", L"プレイ回数"}, {L"기록", L"Record", L"記録"}, {L"기록 없음", L"No record", L"記録なし"},
    {L"경로", L"Path", L"パス"},
    {L"5키", L"5 Keys", L"5鍵"}, {L"7+1키", L"7 Keys", L"7鍵"}, {L"10키", L"10 Keys", L"10鍵"},
    {L"14키", L"14 Keys", L"14鍵"}, {L"24키", L"24 Keys", L"24鍵"},
    {L"4키", L"4 Keys", L"4鍵"}, {L"6키", L"6 Keys", L"6鍵"}, {L"8키", L"8 Keys", L"8鍵"}, {L"PMS 9키", L"PMS 9 Keys", L"PMS 9鍵"},
    {L"기타", L"Other", L"その他"}, {L"판별 불가", L"Unknown", L"判別不可"},
    // Chart preview
    {L"레인에서 마디를 드래그하세요", L"Drag across bars on the lanes", L"レーン上で小節をドラッグ"},
    {L"이 구간 연습 (Enter)", L"Practice This Section (Enter)", L"この区間を練習 (Enter)"},
    {L"코스 종료 후 구간 연습 가능", L"Finish the course to practise a section", L"コース終了後に区間練習できます"},
    {L"고점 밀도", L"Densest", L"最高密度"}, {L"저점 밀도", L"Sparsest", L"最低密度"}, {L"BPM 변화", L"BPM Change", L"BPM変化"},
    {L"#RANDOM 분기", L"#RANDOM Branch", L"#RANDOM分岐"}, {L"#SWITCH 분기", L"#SWITCH Branch", L"#SWITCH分岐"},
    {L"판정 변화", L"Judge Change", L"判定変化"}, {L"첫 지뢰", L"First Mine", L"最初の地雷"},
    {L"노트/초", L" notes/s", L"ノーツ/秒"}, {L"초", L"s", L"秒"}, {L"마디", L"Bar", L"小節"},
    // Song memos
    {L"곡 메모", L"Song Memo", L"曲メモ"}, {L"이 메모를 삭제할까요?", L"Delete this memo?", L"このメモを削除しますか？"},
    {L"이 곡은 채보 해시를 알 수 없어 메모를 남길 수 없습니다.", L"This song has no chart hash, so a memo cannot be saved.",
     L"この曲は譜面ハッシュが分からないため、メモを残せません。"},
    {L"메모는 4,000자까지 쓸 수 있습니다.", L"A memo can hold up to 4,000 characters.", L"メモは4,000文字までです。"},
    {L"메모를 더 저장할 수 없습니다. 필요 없는 메모를 지워 주세요.", L"No more memos can be saved. Delete some you no longer need.",
     L"これ以上メモを保存できません。不要なメモを削除してください。"},
    {L"메모 파일을 읽을 수 없어 저장하지 않았습니다.", L"The memo file could not be read, so nothing was saved.",
     L"メモファイルを読み込めないため、保存していません。"},
    {L"메모를 저장하지 못했습니다.", L"Could not save the memo.", L"メモを保存できませんでした。"},
    {L"메모 파일을 읽을 수 없습니다.", L"Could not read the memo file.", L"メモファイルを読み込めません。"},
    // Play tools (F7). The Korean column matches dialog 3100 in app.rc.
    {L"Soluthm  /  플레이 · 라이브러리", L"Soluthm  /  Play & Library", L"Soluthm  /  プレイ・ライブラリ"},
    {L"녹색 숫자 (0 = CLASSIC, 1 - 2000 = FLOATING)", L"Green number (0 = CLASSIC, 1 - 2000 = FLOATING)", L"緑数字 (0 = CLASSIC, 1 - 2000 = FLOATING)"},
    {L"플레이 음량 정규화", L"Normalize play", L"プレイ音量を正規化"},
    {L"미리듣기 음량 정규화", L"Normalize preview", L"プレビュー音量を正規化"},
    {L"지뢰 제거 (NO MINE)", L"NO MINE", L"地雷なし (NO MINE)"},
    {L"LN 제거 (LEGACY NOTE)", L"LEGACY NOTE", L"LN解除 (LEGACY NOTE)"},
    {L"7KEY 트레이너 / 1xx4xxx (비우면 끔)", L"7KEY trainer  /  1xx4xxx  (blank = off)", L"7KEYトレーナー / 1xx4xxx (空欄=オフ)"},
    {L"마지막", L"Last", L"前回"},
    {L"타깃  /  #1, next, best, @별칭, profile:id", L"Target  /  #1, next, best, @alias, profile:id", L"ターゲット  /  #1, next, best, @別名, profile:id"},
    {L"라이브러리 필터", L"Library filters", L"ライブラリフィルター"},
    {L"검색 조건  /  level:12  lamp:<hard  artist:xi  ln:true", L"Query  /  level:12  lamp:<hard  artist:xi  ln:true", L"検索条件  /  level:12  lamp:<hard  artist:xi  ln:true"},
    {L"가상 폴더  /  폴더를 고르거나 이름을 입력하세요", L"Virtual folder  /  choose a folder or enter a name", L"仮想フォルダー  /  フォルダーを選ぶか名前を入力"},
    {L"저장", L"Save", L"保存"},
    {L"삭제", L"Delete", L"削除"},
    {L"적용: 저장한 이름은 ROOT 폴더로 열고, 그 외에는 검색 조건으로 목록을 거릅니다.", L"Apply: a saved name opens its ROOT folder, else the query filters the list.", L"適用: 保存名はROOTフォルダーで開き、それ以外は検索条件で絞り込みます。"},
    {L"적용", L"Apply", L"適用"},
    {L"취소", L"Cancel", L"キャンセル"},
    {L"저장된 7KEY 배치가 없습니다.", L"No saved 7KEY arrangement.", L"保存された7KEY配置がありません。"},
    {L"잘못된 검색 조건: ", L"Invalid query: ", L"検索条件が正しくありません: "},
    {L"폴더 이름을 확인하세요.", L"Check the folder name.", L"フォルダー名を確認してください。"},
    {L"검색 조건을 입력하세요.", L"Enter a query.", L"検索条件を入力してください。"},
    {L"최대 64개까지 저장할 수 있습니다.", L"You can save up to 64 filters.", L"保存できるのは64件までです。"},
    {L"폴더 저장 실패", L"Could not save the folder.", L"フォルダーを保存できませんでした。"},
    {L"녹색 숫자는 0~2000 사이로 입력하세요.", L"Enter a green number from 0 to 2000.", L"緑数字は0～2000で入力してください。"},
    {L"1~7을 중복 없이 입력하고 랜덤 자리는 x로 채우세요.", L"Use each of 1-7 at most once and fill random lanes with x.", L"1～7を重複なく入力し、ランダムの位置はxにしてください。"},
    {L"타깃을 확인하세요.", L"Check the target.", L"ターゲットを確認してください。"},
    {L"설정 저장 실패", L"Could not save the settings.", L"設定を保存できませんでした。"},
};

std::wstring chartUiText(std::wstring_view korean) {
    const auto language = effectiveSettingsLanguage();
    if (language != SettingsLanguage::Korean)
        for (const auto& row : chartUiTranslations)
            if (row.korean == korean) return std::wstring(language == SettingsLanguage::Japanese ? row.japanese : row.english);
    return std::wstring(korean);
}

// A chart's own numbers can be of any size; unlike number(), this never outgrows its buffer.
std::wstring chartNumber(double value) {
    wchar_t buffer[40]{};
    swprintf_s(buffer, L"%.7g", value);
    return buffer;
}
