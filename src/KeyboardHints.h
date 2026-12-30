#pragma once

#include "Hotkeys.h"

namespace settings::hotkeys {
// A shortcut is useful only if the entire chord can be displayed.
template<class Format>
std::wstring Keycaps(int code,const std::wstring& fallback,Format format) {
    if (!code || !Valid(RF_PAGE_KEYBOARD,code)) return fallback;
    std::wstring result;
    for (int vk : {code&RF_KEY_CTRL ? 17 : 0,code&RF_KEY_SHIFT ? 16 : 0,
                   code&RF_KEY_ALT ? 18 : 0,code&255}) {
        if (!vk) continue;
        const wchar_t glyph=format(uint8_t(vk));
        if (!glyph) return fallback;
        if (!result.empty()) result+=L" + ";
        result+=glyph;
    }
    return result;
}

// Options displays two keyboard columns followed by a mouse column.
// Neither modified shortcuts nor modified game slots are a bare key match.
struct GameKey {
    uint8_t key,modifiers;
    bool Matches(int code) const { return key && !modifiers && key==code; }
};
inline bool MatchesKeyboard(int code,GameKey primary,GameKey secondary) {
    return primary.Matches(code) || secondary.Matches(code);
}

inline std::wstring Warning(int matches,const std::wstring& action) {
    if (!matches) return {};
    if (action.empty() || action.front()==L'$' || action.size()>70 ||
        action.find_first_of(L"<>\r\n")!=std::wstring::npos)
        return L"This key is also assigned in the game.";
    return L"Also used for "+action+(matches>1 ? L" and other actions." : L".");
}
}

namespace settings::ui {
std::wstring KeyboardLabel(uintptr_t text,int code,const std::wstring& fallback);
std::wstring KeyboardWarning(uintptr_t menu,int code);
}
