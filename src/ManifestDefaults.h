#pragma once
#include "Json.h"
#include <filesystem>
#include <stdexcept>
#include <string>

// Expand short schema 2 declarations in memory. The ordinary parser still
// validates every control, binding, file name, and apply policy.
namespace settings::mcm::manifest {
using namespace portable_json;

inline void DefaultText(Json& object, const wchar_t* key, const std::wstring& text) {
    if (!object.contains(utf::Bytes(key))) object[utf::Bytes(key)] = utf::Bytes(text);
}

inline std::wstring Label(std::wstring id, size_t limit) {
    // The last component is usually the mod name in an author.mod ID.
    const auto dot = id.rfind(L'.');
    if (dot != id.npos && dot + 1 < id.size()) id.erase(0, dot + 1);
    std::wstring label;
    bool space = false, lower = false;
    for (auto c : id) {
        if (c == L'_' || c == L'-' || c == L' ') {
            space = true;
            continue;
        }
        bool upper = c >= L'A' && c <= L'Z';
        if (!label.empty() && (space || (lower && upper))) label += L' ';
        lower = c >= L'a' && c <= L'z';
        if (lower && (label.empty() || space)) c = static_cast<wchar_t>(c - L'a' + L'A');
        label += c;
        space = false;
    }
    if (label.size() > limit) {
        label.resize(limit - 3);
        if (label.back() >= 0xd800 && label.back() <= 0xdbff) label.pop_back();
        label += L"...";
    }
    return label;
}

inline void ControlDefaults(Json& item) {
    if (!item.contains("label"))
        DefaultText(item, L"label", Label(JsonText(item.at("id")), 32));
    if (!item.contains("help"))
        DefaultText(item, L"help", L"Configure " + JsonText(item.at("label")) + L".");
    if (!item.contains("type")) {
        const auto& kind = item.at("default");
        bool range = item.contains("min") || item.contains("max") || item.contains("step");
        bool choices = item.contains("choices");
        if (kind.is_boolean() && !range && !choices) DefaultText(item, L"type", L"toggle");
        else if (kind.is_number() && range && !choices) DefaultText(item, L"type", L"slider");
        else if (kind.is_string() && !range &&
                 (choices || utf::Wide(item.value("control", ""))==L"text")) DefaultText(item, L"type", L"dropdown");
        else throw std::runtime_error("ambiguous control");
    }
    if (JsonText(item.at("type")) == L"slider" && !item.contains("step"))
        item["step"] = 1;
}

inline void Bind(Json& item, const Json& config) {
    if (item.contains("binding")) throw std::runtime_error("choose config or per-setting bindings");
    const auto file = JsonText(config.at("file"));
    const auto ext = std::filesystem::path(file).extension().wstring();
    const bool ini = !_wcsicmp(ext.c_str(), L".ini");
    if (!ini && _wcsicmp(ext.c_str(), L".json")) throw std::runtime_error("expected INI or JSON");
    Json binding = Json::object();
    DefaultText(binding, L"format", ini ? L"ini" : L"json");
    binding["file"] = config.at("file");
    binding["key"] = item.at(item.contains("key") ? "key" : "id");
    if (item.contains("section")) binding["section"] = item.at("section");
    else if (config.contains("section")) binding["section"] = config.at("section");
    item["binding"] = binding;
}

inline void Expand(Json& data, std::string* section = nullptr) {
    if (!data.contains("name"))
        DefaultText(data, L"name", Label(JsonText(data.at("id")), 28));
    if (!data.contains("description"))
        DefaultText(data, L"description", L"Settings for " + JsonText(data.at("name")) + L".");
    const bool shared = data.contains("config");
    Json config;
    if (shared) {
        config = AsObject(data.at("config"));
        for (const auto& entry : config.items())
            if (entry.key() != "file" && entry.key() != "section")
                throw std::runtime_error("unknown config property");
        if (!AsArray(data.at("settings")).size()) throw std::runtime_error("config requires settings");
    }
    if (!data.contains("settings")) return;
    unsigned index=0;
    for (auto& value : AsArray(data.at("settings"))) {
        if (section) *section="settings[" + std::to_string(index++) + "]";
        auto& item = AsObject(value);
        ControlDefaults(item);
        if (shared) Bind(item, config);
        else if (item.contains("section") || item.contains("key"))
            throw std::runtime_error("short bindings require config");
    }
}
}
