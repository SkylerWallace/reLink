#pragma once
#include "Json.h"
#include <algorithm>
#include <stdexcept>

namespace settings::mcm::author {
using namespace portable_json;

// The installed reader tolerates extensions. Catch misspellings more
// strictly in the author tool, before shorthand expansion adds properties.
inline void Keys(const Json& object, std::initializer_list<std::wstring_view> allowed) {
    for (const auto& entry : object.items()) {
        if (std::find(allowed.begin(),allowed.end(),utf::Wide(entry.key()))==allowed.end())
            throw std::runtime_error("unknown property " + entry.key());
    }
}

inline void CheckKeys(const Json& data, bool legacy, std::string& section) {
    Keys(data,{L"schema",L"id",L"name",L"description",L"version",L"author",L"icon",L"banner",
               L"management",L"config",L"settings",L"capabilities",L"layout",L"shaderCache"});
    if (legacy && (data.contains("management") || data.contains("config") || data.contains("capabilities")))
        throw std::runtime_error("use reLink.json for schema 2 features");
    if (data.contains("management")) {
        section="management";
        const auto& setup=AsObject(data.at("management"));
        Keys(setup,{L"type",L"order",L"requires",L"versions",L"conflicts",L"contributions",L"patches",
                    L"variants",L"preserveName",L"phase",L"adapter",L"binary",L"standaloneSha256",L"autoStart",L"hot",L"actor",L"provider",
                    L"followWorld",L"settingsFunction",L"callbacks"});
        if (JsonText(setup.at("type"))!=L"blueprint")
            for (auto key : {L"actor",L"provider",L"followWorld",L"settingsFunction",L"callbacks"})
                if (setup.contains(utf::Bytes(key))) throw std::runtime_error("Blueprint property on another package type");
        if (setup.contains("contributions"))
            for (const auto& entry : AsArray(setup.at("contributions")))
                Keys(AsObject(entry),{L"id",L"kind",L"reference",L"label"});
        if (setup.contains("patches"))
            for (const auto& entry : AsArray(setup.at("patches")))
                Keys(AsObject(entry),{L"id",L"path",L"requires",L"versions",L"supersedes"});
    }
    if (data.contains("settings")) {
        unsigned index=0;
        for (const auto& value : AsArray(data.at("settings"))) {
            section="settings[" + std::to_string(index++) + "]";
            const auto& item=AsObject(value);
            Keys(item,{L"id",L"type",L"default",L"label",L"help",L"apply",L"min",L"max",L"step",
                       L"choices",L"binding",L"section",L"key",L"control",L"group",L"page",L"visibleWhen",L"preview"});
            if (legacy && (item.contains("binding") || item.contains("apply") || item.contains("section") || item.contains("key")))
                throw std::runtime_error("use reLink.json for setting bindings and apply policies");
            if (item.contains("binding"))
                Keys(AsObject(item.at("binding")),{L"format",L"file",L"section",L"key"});
            if (item.contains("type")) {
                const auto type=JsonText(item.at("type"));
                if ((type!=L"dropdown" && item.contains("choices")) ||
                    (type!=L"slider" && (item.contains("min") || item.contains("max") || item.contains("step"))))
                    throw std::runtime_error("control options disagree with type");
            }
        }
    }
    section="manifest";
}
}
