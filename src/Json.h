#pragma once
#include "../third_party/nlohmann/json.hpp"
#include "Utf.h"
#include <stdexcept>
#include <string_view>

namespace portable_json {
using Json = nlohmann::json;

// Bound recursion during parsing, destruction, and serialization. A raw NUL
// can otherwise terminate the lexer before the end of the supplied buffer.
inline Json ParseJson(std::string_view bytes, Json::value_t root = Json::value_t::object) {
    if (bytes.find('\0') != bytes.npos) throw std::runtime_error("unexpected NUL in JSON");
    auto result = Json::parse(bytes, [](int depth, Json::parse_event_t, Json&) {
        if (depth > 64) throw std::runtime_error("JSON nesting exceeds 64 levels");
        return true;
    });
    if (result.type() != root) throw std::runtime_error("unexpected JSON root type");
    return result;
}

template<class T>
T& AsObject(T& value) {
    if (!value.is_object()) throw std::runtime_error("expected JSON object");
    return value;
}

template<class T>
T& AsArray(T& value) {
    if (!value.is_array()) throw std::runtime_error("expected JSON array");
    return value;
}

inline std::wstring JsonText(const Json& value) {
    return utf::Wide(value.get_ref<const std::string&>());
}

inline double JsonNumber(const Json& value) {
    if (!value.is_number()) throw std::runtime_error("expected JSON number");
    return value.get<double>();
}
}
