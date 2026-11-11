#include "../src/IndependentGauge.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace sevenmania::independent_gauge;

static bool near(float a, float b) { return std::fabs(a - b) < 0.001f; }

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
        std::abort(); \
    } \
} while (false)

int main() {
    Bank bank;
    CHECK(!bank.configure(Profile::SevenKeys, 0, 100));
    CHECK(!bank.configure(Profile::SevenKeys, std::numeric_limits<double>::infinity(), 100));
    CHECK(!bank.configure(Profile::SevenKeys, 200, 0));
    CHECK(near(bank.value(Kind::Normal), 0));
    CHECK(bank.configure(Profile::SevenKeys, 200, 100));
    CHECK(near(bank.value(Kind::Normal), 20));
    CHECK(near(bank.value(Kind::Hard), 100));
    CHECK(!bank.qualified(Kind::Normal));
    CHECK(bank.qualified(Kind::Hard));
    bank.apply(Event::Great);
    CHECK(near(bank.value(Kind::AssistEasy), 22));
    CHECK(near(bank.value(Kind::Easy), 22));
    CHECK(near(bank.value(Kind::Normal), 22));
    bank.setValue(Kind::Hard, 50);
    bank.setValue(Kind::ExHard, 50);
    bank.apply(Event::PGreat);
    CHECK(near(bank.value(Kind::Hard), 50.15f));
    CHECK(near(bank.value(Kind::ExHard), 50.15f));

    // Strictly less than each threshold; the unmodified value chooses the multiplier.
    for (int n = 1; n <= 5; ++n) {
        CHECK(bank.configure(Profile::SevenKeys, 200, 100));
        bank.setValue(Kind::Hard, n * 10.0f - 0.01f);
        bank.setValue(Kind::Class, n * 5.0f - 0.01f);
        bank.apply(Event::Bad);
        CHECK(near(bank.value(Kind::Hard), n * 10.0f - 0.01f - 5.0f * (0.3f + n * 0.1f)));
        CHECK(near(bank.value(Kind::Class), n * 5.0f - 0.01f - 1.5f * (0.3f + n * 0.1f)));
    }
    CHECK(bank.configure(Profile::SevenKeys, 200, 100));
    bank.setValue(Kind::Hard, 10);
    bank.apply(Event::Bad, .5f);
    CHECK(near(bank.value(Kind::Hard), 8.75f));
    bank.setValue(Kind::Hard, 0);
    bank.setValue(Kind::Hard, 50);
    bank.apply(Event::PGreat);
    CHECK(near(bank.value(Kind::Hard), 0));
    CHECK(!bank.qualified(Kind::Hard));

    CHECK(bank.configure(Profile::BeatorajaLR2, 2000, 1000));
    bank.apply(Event::Good);
    CHECK(near(bank.value(Kind::AssistEasy), 21.2f));
    CHECK(near(bank.value(Kind::Easy), 21.2f));
    CHECK(near(bank.value(Kind::Normal), 21));
    bank.setValue(Kind::Hard, 29);
    bank.setValue(Kind::Class, 29);
    bank.setValue(Kind::ExClass, 29);
    bank.setValue(Kind::ExHard, 29);
    bank.apply(Event::Bad);
    CHECK(near(bank.value(Kind::Hard), 25.4f));
    CHECK(near(bank.value(Kind::Class), 27.8f));
    CHECK(near(bank.value(Kind::ExClass), 25.4f));
    CHECK(near(bank.value(Kind::ExHard), 17));

    // Test both sides of every TOTAL boundary with no note-count correction.
    const double boundaries[] = {240, 230, 210, 200, 180, 160, 150, 130, 120};
    const double factors[] = {1, 1.11, 1.25, 1.5, 1.666, 2, 2.5, 3.333, 5, 10};
    for (int i = 0; i < 9; ++i) {
        CHECK(bank.configure(Profile::BeatorajaLR2, boundaries[i], 1000));
        bank.apply(Event::Bad);
        CHECK(near(bank.value(Kind::Hard), static_cast<float>(100 - 6 * factors[i])));
        CHECK(bank.configure(Profile::BeatorajaLR2, boundaries[i] - 0.001, 1000));
        bank.apply(Event::Bad);
        CHECK(near(bank.value(Kind::Hard), static_cast<float>(100 - 6 * factors[i + 1])));
    }
    const std::size_t noteCounts[] = {1001, 1000, 750, 500, 250, 100, 10, 2, 1};
    const double noteFactors[] = {1, 1, 1, 1, 1, 1, 3.312, 9.584, 10.096};
    for (int i = 0; i < 9; ++i) {
        CHECK(bank.configure(Profile::BeatorajaLR2, 240, noteCounts[i]));
        bank.apply(Event::Bad);
        CHECK(near(bank.value(Kind::Hard), static_cast<float>(100 - 6 * noteFactors[i])));
        CHECK(near(bank.value(Kind::ExHard), static_cast<float>(std::max(0.0, 100 - 12 * noteFactors[i]))));
    }
    // The two corrections are combined by maximum and then HARD guts is applied.
    CHECK(bank.configure(Profile::BeatorajaLR2, 200, 500));
    bank.setValue(Kind::Hard, 20);
    bank.apply(Event::Bad, .5f);
    CHECK(near(bank.value(Kind::Hard), 17.3f));

    CHECK(bank.configure(Profile::SevenKeys, 200, 100));
    bank.setValue(Kind::Hard, 20);
    bank.mineDamage(5);
    CHECK(near(bank.value(Kind::Hard), 15));
    bank.mineDamage(1000);
    CHECK(near(bank.value(Kind::Normal), 2));
    CHECK(near(bank.value(Kind::Hard), 0));
    bank.hcnTick(true);
    CHECK(near(bank.value(Kind::Hard), 0));
    CHECK(near(bank.value(Kind::Normal), 3));
    CHECK(bank.configure(Profile::SevenKeys, 200, 100));
    bank.setValue(Kind::Hard, 20);
    bank.hcnTick(false);
    CHECK(near(bank.value(Kind::Hard), 18.5f));
    CHECK(near(bank.value(Kind::Normal), 18.5f));

    CHECK(bank.configure(Profile::SevenKeys, 160, 100));
    bank.setValue(Kind::AssistEasy, 0);
    bank.setValue(Kind::Easy, 0);
    bank.setValue(Kind::Normal, 0);
    CHECK(near(bank.value(Kind::AssistEasy), 2));
    CHECK(near(bank.value(Kind::Easy), 2));
    CHECK(near(bank.value(Kind::Normal), 2));
    bank.setValue(Kind::Hard, 50);
    bank.apply(Event::PGreat);
    CHECK(near(bank.value(Kind::Hard), 50));
    bank.setValue(Kind::AssistEasy, 60);
    bank.setValue(Kind::Easy, 79.9f);
    CHECK(bank.qualified(Kind::AssistEasy));
    CHECK(!bank.qualified(Kind::Easy));
    CHECK(!bank.configure(Profile::SevenKeys, -1, 100));
    CHECK(near(bank.value(Kind::AssistEasy), 0));
    CHECK(!bank.qualified(Kind::AssistEasy));
}
