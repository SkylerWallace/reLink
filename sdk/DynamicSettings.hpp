#pragma once
#include "SettingsPage.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <functional>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace rf {
// V2 sliders are discrete. Keep exact current and reset values even between
// ticks. Use a moving window for open ranges and rebuild after each edit.
template<class T>
std::vector<T> NumberChoices(T current, T initial, double step,
    T low = (std::numeric_limits<T>::lowest)(), T high = (std::numeric_limits<T>::max)()) {
    static_assert(std::is_same_v<T,int> || std::is_same_v<T,float> || std::is_same_v<T,double>);
    if (!std::isfinite(current) || !std::isfinite(initial) || !std::isfinite(step) ||
        !std::isfinite(low) || !std::isfinite(high) || low >= high || step <= 0 ||
        current < low || current > high || initial < low || initial > high) return {};
    if constexpr (std::is_integral_v<T>) if (std::floor(step) != step) return {};
    std::vector<T> values{current, initial};
    const double span = double(high) - double(low);
    const bool full = span / step <= 508;
    if (full) values.push_back(high);
    const double origin = full ? low : current;
    // Reopening a decimal slider must not add the rounding error of the
    // saved float to every tick. Use an absolute tick only when it exactly
    // round-trips to the original value. Preserve off-grid values as-is.
    const double tick = std::round(origin / step);
    const bool aligned = std::abs(tick) < 0x1p52 &&
        tick * step >= low && tick * step <= high && static_cast<T>(tick * step) == origin;
    for (int i = full ? 0 : -254; i <= (full ? 508 : 254); ++i) {
        const double value = aligned ? (tick + i) * step : origin + i * step;
        if (value >= low && value <= high) values.push_back(static_cast<T>(value));
    }
    std::sort(values.begin(), values.end());
    values.erase(std::unique(values.begin(), values.end()), values.end());
    if (values.size() < 2) return {};
    return values;
}

// Captured setters live until the next successful description. Capture model
// keys by value, never references to temporary rows or vector elements.
class DynamicRows {
    using Setter = std::function<bool(int)>;
    struct Binding {
        std::wstring id;
        int count, initial;
        Setter set;
    };
    std::vector<Binding> bindings;
    RF_EmitRow emit;
    void* context;
    bool valid = true;
    bool any = false;

    static std::wstring Clean(std::wstring text, size_t limit) {
        if (text.size() > limit) text.resize(limit);
        if (!text.empty() && text.back() >= 0xd800 && text.back() <= 0xdbff) text.pop_back();
        for (auto& c : text) {
            if (c < 32) c = L' ';
            if (c == L'<') c = L'\u2039';
        }
        return text.empty() ? L"-" : text;
    }

    bool Add(const std::wstring& id, const std::wstring& label, const std::wstring& help,
             unsigned kind, std::vector<std::wstring> choices, unsigned current, unsigned initial, Setter set) {
        if (!valid) return false;
        const bool link = kind == RF_NODE_LINK;
        if (!link && (!set || choices.size() < 2 || choices.size() > 512 ||
                      current >= choices.size() || initial >= choices.size())) return valid = false;
        std::vector<const wchar_t*> names;
        names.reserve(choices.size());
        for (auto& value : choices) {
            value = Clean(std::move(value), 64);
            names.push_back(value.c_str());
        }
        auto title = Clean(label, 64), hint = Clean(help, 160);
        RF_TreeRow row{id.c_str(), title.c_str(), hint.c_str(), kind, unsigned(names.size()),
            link ? nullptr : names.data(), initial, current, current};
        if (!emit(context, &row)) return valid = false;
        if (!link) bindings.push_back({id, int(row.count), int(initial), std::move(set)});
        any = true;
        return true;
    }
    template<auto> friend class DynamicPage;
    DynamicRows(RF_EmitRow fn, void* ctx) : emit(fn), context(ctx) {}

public:
    bool Link(const std::wstring& id, const std::wstring& label, const std::wstring& help) {
        return Add(id, label, help, RF_NODE_LINK, {}, 0, 0, {});
    }
    bool Toggle(const std::wstring& id, const std::wstring& label, const std::wstring& help,
                bool current, bool initial, std::function<bool(bool)> set) {
        return Add(id, label, help, RF_NODE_CHECK, {L"Off", L"On"}, current, initial, std::move(set));
    }
    bool Choice(const std::wstring& id, const std::wstring& label, const std::wstring& help,
                std::vector<std::wstring> choices, unsigned current, unsigned initial, Setter set,
                bool searchable = false) {
        return Add(id, label, help, searchable ? RF_NODE_SEARCH : RF_NODE_CHOICE,
                   std::move(choices), current, initial, std::move(set));
    }
    template<class T, class Set>
    bool Number(const std::wstring& id, const std::wstring& label, const std::wstring& help,
                std::vector<T> values, T current, T initial, Set set) {
        if (values.size() > 512) return valid = false;
        std::vector<std::wstring> choices;
        choices.reserve(values.size());
        for (T value : values) {
            char buffer[64];
            auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
            if (result.ec != std::errc{} || !std::isfinite(value)) return valid = false;
            choices.emplace_back(buffer, result.ptr);
        }
        auto index = [&](T v) { return unsigned(std::find(values.begin(), values.end(), v) - values.begin()); };
        const auto now = index(current), reset = index(initial);
        return Add(id, label, help, RF_NODE_SLIDER, std::move(choices), now, reset,
            [values = std::move(values), set = std::move(set)](int i) { return set(values[i]); });
    }
};

// Use a distinct builder per registered page. V2 serializes description and
// change on the menu thread. The model supplies persistence and synchronization.
template<auto Build>
class DynamicPage {
    static inline std::wstring route;
    static inline std::vector<DynamicRows::Binding> bindings;
    static int Describe(const wchar_t* path, RF_EmitRow emit, void* ctx) noexcept {
        if (!path || !emit) return 0;
        try {
            DynamicRows rows(emit, ctx);
            std::wstring next(path);
            if (!Build(next, rows) || !rows.valid || !rows.any) return 0;
            route.swap(next);
            bindings.swap(rows.bindings);
            return RF_TREE_OK;
        } catch (...) { return 0; }
    }
    static int Change(const wchar_t* path, const wchar_t* id, int index) noexcept {
        if (!path || !id || route != path || index < -1) return 0;
        try {
            for (const auto& row : bindings) {
                if (row.id == id && index < row.count)
                    return row.set(index == -1 ? row.initial : index) ? 1 : 0;
            }
        } catch (...) {}
        return 0;
    }
public:
    // Keep the returned descriptor, base fields, and strings for process life.
    static RF_SettingsPageV2 Make(RF_SettingsPage base, const wchar_t* label) {
        base.version = RF_SETTINGS_PAGE_V2;
        base.size = sizeof(RF_SettingsPageV2);
        return {base, label, Describe, Change, nullptr};
    }
};
} // namespace rf
