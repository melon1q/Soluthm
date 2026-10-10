#include "Judgement.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    try {
        for (double sign : {-1.0, 1.0}) {
            require(judgeTimingOffset(sign * JUDGEMENT_PGREAT_SECONDS) == TimingJudgement::PGreat, "PGREAT boundary");
            require(judgeTimingOffset(sign * (JUDGEMENT_PGREAT_SECONDS + 0.000001)) == TimingJudgement::Great, "GREAT lower boundary");
            require(judgeTimingOffset(sign * JUDGEMENT_GREAT_SECONDS) == TimingJudgement::Great, "GREAT boundary");
            require(judgeTimingOffset(sign * (JUDGEMENT_GREAT_SECONDS + 0.000001)) == TimingJudgement::Good, "GOOD lower boundary");
            require(judgeTimingOffset(sign * JUDGEMENT_GOOD_SECONDS) == TimingJudgement::Good, "GOOD boundary");
            require(judgeTimingOffset(sign * (JUDGEMENT_GOOD_SECONDS + 0.000001)) == TimingJudgement::Bad, "BAD lower boundary");
            require(judgeTimingOffset(sign * JUDGEMENT_BAD_SECONDS) == TimingJudgement::Bad, "BAD boundary");
            require(judgeTimingOffset(sign * (JUDGEMENT_BAD_SECONDS + 0.000001)) == TimingJudgement::Poor, "POOR beyond BAD window");
        }
        require(JUDGEMENT_WINDOW_SECONDS == 0.25, "late miss window is not 250ms");
        std::cout << "JudgementTests: symmetric PGREAT/GREAT/GOOD/BAD/POOR boundaries passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "JudgementTests failed: " << error.what() << '\n';
        return 1;
    }
}
