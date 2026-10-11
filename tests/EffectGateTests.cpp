#include "ExclusiveEffectGate.h"

#include <iostream>

int main() {
    ExclusiveEffectGate gate;
    if (!gate.reserve(0, 1000, 100) || gate.reserve(10, 20, 100) || gate.reserve(1099, 20, 100)) {
        std::cerr << "Overlapping UI effects must be ignored while the first effect is reserved.\n";
        return 1;
    }
    if (!gate.reserve(1100, 20, 100) || gate.reservedUntil() != 1220) {
        std::cerr << "A new UI effect should be accepted after the first effect and queued audio finish.\n";
        return 1;
    }
    gate.reset();
    if (!gate.reserve(0, 1, 0)) return 1;
    std::cout << "EffectGateTests passed.\n";
    return 0;
}
