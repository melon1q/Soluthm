#include "ChartRules.h"
#include <filesystem>
#include <iostream>
#include <set>

namespace fs = std::filesystem;

bool supported(const fs::path& path) {
    auto extension = path.extension().wstring();
    for (auto& ch : extension)
        if (ch >= L'A' && ch <= L'Z') ch += L'a' - L'A';
    return extension == L".bms" || extension == L".bme" || extension == L".bml" ||
        extension == L".pms" || extension == L".bmson" || extension == L".mbm";
}

void skipped(const fs::path& path, const char* reason) {
    const auto name = path.u8string();
    std::cerr.write(reinterpret_cast<const char*>(name.data()), name.size());
    std::cerr << ": " << reason << '\n';
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) {
        std::cerr << "Usage: SoluthmIRChartCatalog <chart file or folder>\n";
        return 2;
    }
    const fs::path input(argv[1]);
    try {
        const bms::BmsParser parser(false, 0, false);
        std::set<std::wstring> seen;
        const auto inspect = [&](const fs::path& path) {
            if (!supported(path)) return;
            const auto result = parser.parse(path);
            const auto& chart = result.chart;
            const auto notes = bms::judgementNoteCount(chart);
            if (!result.errors.empty() || notes == 0 || notes > 1'000'000 ||
                    chart.sha256.size() != 64 || chart.sha256.find_first_not_of(L"0123456789abcdef") != std::wstring::npos) {
                skipped(path, "invalid or unsupported chart");
                return;
            }
            if (!chart.randomSelections.empty()) {
                skipped(path, "RANDOM chart requires registration per branch");
                return;
            }
            for (const auto& note : chart.notes) {
                if (note.longNote() && note.mode == bms::LongNoteMode::HCN) {
                    skipped(path, "HCN chart requires a verified combo_limit");
                    return;
                }
            }
            if (seen.insert(chart.sha256).second) {
                for (auto ch : chart.sha256) std::cout.put(static_cast<char>(ch));
                std::cout << '\t' << notes << '\n';
            }
        };
        if (fs::is_regular_file(input)) inspect(input);
        else if (fs::is_directory(input)) {
            for (const auto& entry : fs::recursive_directory_iterator(input))
                if (entry.is_regular_file()) inspect(entry.path());
        } else {
            skipped(input, "input is neither a chart file nor a folder");
            return 2;
        }
        if (!seen.empty() && std::cout) return 0;
        std::cerr << "No charts ready for registration.\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }
    return 1;
}
