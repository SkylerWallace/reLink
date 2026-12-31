#pragma once
#include <cstdint>

namespace settings::archives {
enum class Verdict { Pass, Warn, Block };
struct Integrity {
    Verdict verdict{Verdict::Pass};
    const wchar_t* reason{};
    uint64_t emptyId{};
    bool marked{};
};

Integrity CheckArchive(const wchar_t* pak, bool required) noexcept;
}
