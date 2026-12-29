#pragma once
#include "Controls.h"

namespace settings::mcm {
// Preserve unrelated lines, comments, and line endings. Fail on ambiguous
// mappings instead of choosing the first matching key.
class Ini {
    std::wstring text;
public:
    struct Location {
        size_t start{}, length{};
        bool section{}, found{};
    };
    explicit Ini(std::wstring contents) : text(std::move(contents)) {}
    int Read(Field& field, Location* observed = nullptr) const;
    void Set(const Field& field);
    const std::wstring& Text() const { return text; }
private:
    Location Find(const Binding& binding) const;
};
}
