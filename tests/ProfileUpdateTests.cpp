#include "ProfileUpdate.h"
#include <iostream>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { ++failures; std::cerr << "FAIL: " << what << '\n'; }
}
std::wstring value(const std::filesystem::path& file, const wchar_t* section, const wchar_t* key) {
    wchar_t text[8192]{};
    GetPrivateProfileStringW(section, key, L"<missing>", text, 8192, file.c_str());
    return text;
}
}

int main() {
    const auto file = std::filesystem::temp_directory_path() /
        (L"BmsProfileUpdate-" + std::to_wstring(GetCurrentProcessId()) + L".ini");
    std::filesystem::remove(file);
    const std::wstring large(3000, L'x'); // pushes the section past the first read buffer
    const auto save = [&](bms::ProfileUpdate& update, const wchar_t* speed) {
        check(update.write(L"Display", L"SpeedSteps", speed), "write speed");
        check(update.write(L"Display", L"Large1", large.c_str()), "write large 1");
        check(update.write(L"Display", L"Large2", large.c_str()), "write large 2");
        check(update.write(L"Display", L"Last", L"1"), "write last");
        check(update.write(L"Browse", L"CustomBackground", L""), "write empty value");
        check(update.write(L"Gameplay", L"SongIntroMs", nullptr), "remove missing key");
    };
    {
        bms::ProfileUpdate first(file);
        save(first, L"8");
        check(first.writes() == 5, "a new file writes every value");
    }
    {
        bms::ProfileUpdate same(file);
        save(same, L"8");
        check(same.writes() == 0, "unchanged settings write nothing");
    }
    {
        bms::ProfileUpdate changed(file);
        save(changed, L"9");
        check(changed.writes() == 1, "one changed value writes once");
        check(value(file, L"Display", L"SpeedSteps") == L"9", "changed value stored");
    }
    // Another writer of the same file is seen by the next pass.
    WritePrivateProfileStringW(L"Display", L"SpeedSteps", L"20", file.c_str());
    WritePrivateProfileStringW(L"Gameplay", L"SongIntroMs", L"900", file.c_str());
    {
        bms::ProfileUpdate after(file);
        save(after, L"9");
        check(after.writes() == 2, "outside change restored and legacy key removed");
        check(value(file, L"Display", L"SpeedSteps") == L"9", "restored value");
        check(value(file, L"Gameplay", L"SongIntroMs") == L"<missing>", "legacy key removed");
        check(after.write(L"Display", L"speedsteps", L"9") && after.writes() == 2, "keys ignore case");
    }
    std::filesystem::remove(file);
    return failures ? 1 : 0;
}
