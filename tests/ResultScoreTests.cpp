#include "ResultScore.h"
#include <cstdlib>
#include <iostream>
#include <stdexcept>

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    try {
        ResultScore score;
        score.reset(100);
        require(score.value() == 1'000'000 && score.rank() == L"S", "score must start at maximum with S rank");
        score.apply(TimingJudgement::PGreat);
        score.apply(TimingJudgement::Great);
        require(score.value() == 1'000'000, "top judgements should retain maximum score");
        score.apply(TimingJudgement::Good);
        require(score.value() == 997'500, "GOOD penalty is incorrect");
        score.apply(TimingJudgement::Bad);
        require(score.value() == 991'500, "BAD penalty is incorrect");
        score.apply(TimingJudgement::Poor);
        require(score.value() == 981'500, "POOR penalty is incorrect");
        score.reset(1);
        for (int i = 0; i < 20; ++i) score.apply(TimingJudgement::Poor);
        require(score.value() == 0 && score.rank() == L"F", "score must clamp at zero and produce F rank");
        score.reset(100);
        for (int i = 0; i < 50; ++i) score.apply(TimingJudgement::Poor);
        require(score.rank() == L"C", "rank thresholds should match score bands");
        std::cout << "Result score: penalties, score bounds, and rank thresholds passed.\n";
    } catch (const std::exception& error) {
        std::cerr << "ResultScoreTests failed: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
