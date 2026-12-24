#pragma once

// The helper's messages in the user's language. The code keeps the Korean text, as the game does
// (src/UiText.inl), and it is translated line by line when it is shown.
#include <windows.h>
#include <iterator>
#include <string>
#include <string_view>

namespace soluthm::installer {
enum class Language { Korean, English, Japanese };

inline Language systemLanguage() {
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
        case LANG_KOREAN: return Language::Korean;
        case LANG_JAPANESE: return Language::Japanese;
        default: return Language::English;
    }
}
// The language chosen in the game's settings; the setup's own pages follow Windows instead.
inline Language savedLanguage(const std::wstring& settings) {
    wchar_t code[16]{};
    GetPrivateProfileStringW(L"SettingsWindow", L"Language", L"system", code, DWORD(std::size(code)), settings.c_str());
    const std::wstring_view value = code;
    return value == L"ko" ? Language::Korean : value == L"ja" ? Language::Japanese : value == L"en" ? Language::English : systemLanguage();
}

struct TextRow { std::wstring_view korean, english, japanese; }; // {} stands for a value, at most one a row
inline constexpr TextRow textRows[]{
    {L"Soluthm 업데이트", L"Soluthm Update", L"Soluthmアップデート"},
    {L"취소", L"Cancel", L"キャンセル"},
    {L"취소하는 중...", L"Cancelling...", L"キャンセルしています..."},
    {L"취소했습니다.", L"Cancelled.", L"キャンセルしました。"},
    {L"취소했습니다", L"Cancelled", L"キャンセルしました"},
    {L"새 버전을 확인하는 중...", L"Checking for a new version...", L"新しいバージョンを確認しています..."},
    {L"새 버전 {}을(를) 내려받는 중...", L"Downloading version {}...", L"新しいバージョン{}をダウンロードしています..."},
    {L"{} 버전을 설치하는 중...", L"Installing version {}...", L"バージョン{}をインストールしています..."},
    {L"최신 버전입니다. ({})", L"This is the latest version. ({})", L"最新バージョンです。（{}）"},
    {L"새 버전 {}이(가) 있습니다. 지금 설치할까요?", L"Version {} is available. Install it now?", L"新しいバージョン{}があります。今すぐインストールしますか？"},
    {L"Soluthm을 닫고 설치한 뒤 다시 엽니다.", L"Soluthm closes for the installation and opens again afterwards.", L"Soluthmを閉じてインストールし、その後もう一度開きます。"},
    {L"런처를 닫고 설치한 뒤 다시 엽니다.", L"The launcher closes for the installation and opens again afterwards.", L"ランチャーを閉じてインストールし、その後もう一度開きます。"},
    {L"게임을 종료한 뒤 다시 확인하세요.", L"Close the game and check again.", L"ゲームを終了してから、もう一度確認してください。"},
    {L"업데이트를 시작하지 못했습니다.", L"Could not start the update.", L"アップデートを開始できませんでした。"},
    {L"업데이트를 확인하지 못했습니다.", L"Could not check for updates.", L"アップデートを確認できませんでした。"},
    {L"업데이트 목록을 읽지 못했습니다.", L"Could not read the list of updates.", L"アップデートの一覧を読み込めませんでした。"},
    {L"게임이 실행 중이라 업데이트하지 않았습니다.", L"The game is running, so it was not updated.", L"ゲームが実行中のため、アップデートしませんでした。"},
    {L"내려받지 못했습니다.", L"The download failed.", L"ダウンロードできませんでした。"},
    {L"내려받은 파일이 릴리스의 SHA-256과 달라 설치하지 않았습니다.", L"The downloaded file does not match the release's SHA-256, so it was not installed.", L"ダウンロードしたファイルがリリースのSHA-256と一致しないため、インストールしませんでした。"},
    {L"내려받은 파일을 저장하지 못했습니다.", L"Could not save the downloaded file.", L"ダウンロードしたファイルを保存できませんでした。"},
    {L"내려받은 설치 파일을 실행하지 못했습니다.", L"Could not run the downloaded setup file.", L"ダウンロードしたセットアップファイルを実行できませんでした。"},
    {L"업데이트를 설치하지 못했습니다. 설치 파일을 직접 실행하면 다시 설치할 수 있습니다.", L"Could not install the update. You can run the setup file yourself to install it again.", L"アップデートをインストールできませんでした。セットアップファイルを直接実行すると、もう一度インストールできます。"},
    {L"작업 중 오류가 발생했습니다. 폴더 권한과 남은 공간을 확인하세요.", L"An error occurred. Check the folder's permissions and the free space.", L"処理中にエラーが発生しました。フォルダーの権限と空き容量を確認してください。"},
    {L"설치 프로그램으로 설치한 폴더에서만 사용할 수 있습니다.", L"This only works in a folder that was installed with the setup.", L"セットアップでインストールしたフォルダーでのみ使用できます。"},
    {L"인터넷 연결을 준비하지 못했습니다", L"Could not prepare the internet connection", L"インターネット接続を準備できませんでした"},
    {L"서버에 연결하지 못했습니다", L"Could not connect to the server", L"サーバーに接続できませんでした"},
    {L"요청을 만들지 못했습니다", L"Could not create the request", L"リクエストを作成できませんでした"},
    {L"응답을 받지 못했습니다 (오류 {})", L"No response (error {})", L"応答がありません（エラー {}）"},
    {L"서버가 {} 상태로 응답했습니다", L"The server replied with status {}", L"サーバーがステータス{}を返しました"},
    {L"내려받는 중 연결이 끊겼습니다", L"The connection was lost during the download", L"ダウンロード中に接続が切れました"},
    {L"파일이 너무 큽니다", L"The file is too large", L"ファイルが大きすぎます"},
    {L"이 폴더에는 설치할 수 없습니다.", L"Soluthm cannot be installed in this folder.", L"このフォルダーにはインストールできません。"},
    {L"게임이 실행 중입니다. 게임을 종료한 뒤 다시 설치하세요.", L"The game is running. Close it and install again.", L"ゲームが実行中です。ゲームを終了してから、もう一度インストールしてください。"},
    {L"게임이 실행 중입니다. 게임을 종료한 뒤 다시 삭제하세요.", L"The game is running. Close it and uninstall again.", L"ゲームが実行中です。ゲームを終了してから、もう一度アンインストールしてください。"},
    {L"설치 화면에서 고른 값을 읽지 못해 설정을 저장하지 않았습니다.", L"Your choices from the setup could not be read, so the settings were not saved.", L"セットアップで選んだ内容を読み込めなかったため、設定を保存しませんでした。"},
    {L"게임이 실행 중이라 설정을 저장하지 않았습니다.", L"The game is running, so the settings were not saved.", L"ゲームが実行中のため、設定を保存しませんでした。"},
    {L"스킨을 가져오지 못해 스킨은 바꾸지 않았습니다.", L"The skin could not be imported, so the skin was not changed.", L"スキンを取り込めなかったため、スキンは変更しませんでした。"},
    {L"설치할 수 없는 파일 이름입니다: {}", L"This file name cannot be installed: {}", L"インストールできないファイル名です：{}"},
    {L"설치할 파일이 없습니다.", L"There are no files to install.", L"インストールするファイルがありません。"},
    {L"파일을 쓸 수 없습니다: {}", L"Could not write the file: {}", L"ファイルを書き込めません：{}"},
    {L"게임·런처·편집기를 닫고 다시 시도하세요.", L"Close the game, the launcher and the editor, then try again.", L"ゲーム・ランチャー・エディターを閉じて、もう一度お試しください。"},
    {L"설치 목록을 쓸 수 없습니다.", L"Could not write the list of installed files.", L"インストール一覧を書き込めません。"},
    {L"설치 중 파일 오류가 발생했습니다. 폴더 권한과 남은 공간을 확인하세요.", L"A file error occurred during the installation. Check the folder's permissions and the free space.", L"インストール中にファイルエラーが発生しました。フォルダーの権限と空き容量を確認してください。"},
    {L"설치 목록(install-manifest.txt)이 없어 삭제하지 않았습니다.", L"The list of installed files (install-manifest.txt) is missing, so nothing was deleted.", L"インストール一覧（install-manifest.txt）がないため、削除しませんでした。"},
    {L"지우지 못한 파일이 있습니다. 프로그램을 닫고 다시 시도하세요.", L"Some files could not be deleted. Close the program and try again.", L"削除できなかったファイルがあります。プログラムを閉じて、もう一度お試しください。"},
    {L"설정 위치가 표준 폴더가 아니어서 남겨 두었습니다: {}", L"The settings are not in the standard folder, so they were kept: {}", L"設定の場所が標準のフォルダーではないため、残しました：{}"},
    {L"설정 폴더를 모두 지우지 못했습니다: {}", L"Could not delete all of the settings folder: {}", L"設定フォルダーをすべて削除できませんでした：{}"},
    {L"스킨 폴더를 읽지 못했습니다.", L"Could not read the skin folder.", L"スキンフォルダーを読み込めませんでした。"},
    {L"적용할 LR2 스킨 파일을 찾지 못했습니다.", L"No LR2 skin file to apply was found.", L"適用するLR2スキンファイルが見つかりませんでした。"},
    {L"설정을 저장하지 못했습니다. 게임이 실행 중이면 종료한 뒤 다시 시도하세요.", L"Could not save the settings. If the game is running, close it and try again.", L"設定を保存できませんでした。ゲームが実行中の場合は、終了してからもう一度お試しください。"},
    {L"LR2 스킨 파일(.lr2skin)이 있는 폴더를 고르세요.", L"Choose a folder that holds an LR2 skin file (.lr2skin).", L"LR2スキンファイル（.lr2skin）があるフォルダーを選んでください。"},
    {L"LR2files나 Theme 전체가 아니라 스킨 하나의 폴더를 고르세요.", L"Choose the folder of one skin, not all of LR2files or Theme.", L"LR2filesやTheme全体ではなく、スキン1つのフォルダーを選んでください。"},
    {L"설치 폴더를 포함하는 폴더는 가져올 수 없습니다.", L"A folder that contains the installation folder cannot be imported.", L"インストール先を含むフォルダーは取り込めません。"},
    {L"스킨 폴더가 너무 큽니다.", L"The skin folder is too large.", L"スキンフォルダーが大きすぎます。"},
    {L"스킨 폴더를 복사하지 못했습니다.", L"Could not copy the skin folder.", L"スキンフォルダーをコピーできませんでした。"},
};

// Lines without a row, such as the paths below a message, stay as they are.
inline std::wstring translated(std::wstring_view korean, Language language) {
    if (language == Language::Korean) return std::wstring(korean);
    if (const auto end = korean.find(L'\n'); end != std::wstring_view::npos)
        return translated(korean.substr(0, end), language) + L"\n" + translated(korean.substr(end + 1), language);
    for (const auto& row : textRows) {
        std::wstring text(language == Language::Japanese ? row.japanese : row.english);
        const auto slot = row.korean.find(L"{}");
        if (slot == std::wstring_view::npos) {
            if (row.korean == korean) return text;
            continue;
        }
        const auto before = row.korean.substr(0, slot), after = row.korean.substr(slot + 2);
        if (korean.size() <= before.size() + after.size() || !korean.starts_with(before) || !korean.ends_with(after)) continue;
        return text.replace(text.find(L"{}"), 2, korean.substr(before.size(), korean.size() - before.size() - after.size()));
    }
    return std::wstring(korean);
}
} // namespace soluthm::installer
