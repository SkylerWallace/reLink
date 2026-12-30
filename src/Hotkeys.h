#pragma once
#include "../sdk/SettingsPage.h"
#include <cstdint>
#include <string>

namespace settings::hotkeys {
inline bool Valid(unsigned device,int code) {
    if (code<0) return false;
    if (device==RF_PAGE_CONTROLLER) {
        if (code>65535) return false;
        const int rest=code&(code-1);
        return !(rest&(rest-1));
    }
    if (device!=RF_PAGE_KEYBOARD || code>2047) return false;
    if (!code) return true;
    const int vk=code&255;
    // Keep Escape, Backspace, modifiers alone, and system navigation available.
    return vk>=9 && vk<=254 && vk!=27 && !(vk>=16 && vk<=18) &&
        !(vk>=160 && vk<=165) && !(vk>=91 && vk<=93) &&
        !((code&RF_KEY_ALT) && (vk==9 || vk==115)) && vk!=231;
}

inline bool Overlap(unsigned device,int a,int b) {
    if (!a || !b) return false;
    if (device==RF_PAGE_KEYBOARD) return a==b;
    return (a&b)==a || (a&b)==b;
}

inline std::wstring Label(unsigned device,int code) {
    if (!code) return L"Unassigned";
    std::wstring result;
    if (device==RF_PAGE_CONTROLLER) {
        static constexpr const wchar_t* labels[]={L"D-Pad Up",L"D-Pad Down",L"D-Pad Left",L"D-Pad Right",
            L"Start",L"Select",L"L3",L"R3",L"L1",L"R1",L"L2",L"R2",
            L"Cross / A",L"Circle / B",L"Square / X",L"Triangle / Y"};
        for (int i=0;i<16;++i) if (code&(1<<i)) {
            if (!result.empty()) result+=L" + ";
            result+=labels[i];
        }
        return result;
    }
    if (code&RF_KEY_CTRL) result+=L"Ctrl + ";
    if (code&RF_KEY_SHIFT) result+=L"Shift + ";
    if (code&RF_KEY_ALT) result+=L"Alt + ";
    const int vk=code&255;
    if (vk>=112 && vk<=135) return result+L"F"+std::to_wstring(vk-111);
    if ((vk>='A' && vk<='Z') || (vk>='0' && vk<='9')) return result+wchar_t(vk);
    switch (vk) {
    case 9: return result+L"Tab";
    case 13: return result+L"Enter";
    case 32: return result+L"Space";
    case 33: return result+L"Page Up";
    case 34: return result+L"Page Down";
    case 35: return result+L"End";
    case 36: return result+L"Home";
    case 37: return result+L"Left";
    case 38: return result+L"Up";
    case 39: return result+L"Right";
    case 40: return result+L"Down";
    case 45: return result+L"Insert";
    case 46: return result+L"Delete";
    default: return result+L"Key "+std::to_wstring(vk);
    }
}

// Only the binding dialog waits for release. In play, matching happens
// on the down edge of the last button. Never delay a single-button press.
struct Edges {
    int previous{};
    int Sample(int mask,bool enabled) {
        const bool pressed=(mask&~previous)!=0;
        previous=mask;
        return enabled && pressed && Valid(RF_PAGE_CONTROLLER,mask) ? mask : 0;
    }
};

struct Capture {
    static constexpr int waiting=-1, cancel=-2, invalid=-3;
    unsigned device{};
    int held{},candidate{};
    bool neutral{},tooMany{};
    uint64_t deadline{},backSince{};

    int Keyboard(int vk,int modifiers,bool down,bool repeat) {
        if (down && !repeat && vk==27) return cancel;
        if (down && !repeat && vk==8) return 0;
        if (device!=RF_PAGE_KEYBOARD || repeat || (vk>=16 && vk<=18)) return waiting;
        if (!down) return held && vk==held ? candidate : waiting;
        if (held || !Valid(device,vk|modifiers)) return invalid;
        held=vk;
        candidate=vk|modifiers;
        return waiting;
    }
    int Pad(int mask,int back,uint64_t now=0) {
        if (!neutral) { neutral=!mask; return waiting; }
        if (device!=RF_PAGE_CONTROLLER) return mask==back ? cancel : waiting;
        if (!mask) {
            if (!held) return waiting;
            if (tooMany) return invalid;
            if (candidate==back) return backSince && now-backSince>=1000 ? 0 : cancel;
            return candidate;
        }
        if ((mask&~held) && held && !(mask&held)) tooMany=true;
        if (!held && mask==back) backSince=now;
        if (mask&~held) candidate|=mask;
        held=mask;
        tooMany|=!Valid(RF_PAGE_CONTROLLER,candidate);
        return waiting;
    }
};
}
