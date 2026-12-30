#pragma once
#include <cstdint>
#include <string>

namespace settings::live {
constexpr uint64_t holdMs=550;
enum class Key { None, Up, Down, Left, Right, Confirm, Back, View, Reset, Keyboard, Close, World, PreviousTab, NextTab };

enum class Gesture { None, Pause, Open };

// The game owns the mapping and the initial request. Never infer a new
// press from a held key after a context change.
struct Pause {
    bool pending{};
    uint64_t start{};
    Gesture Sample(bool request,bool down,uint64_t now) {
        if (!pending) {
            if (!request) return Gesture::None;
            if (!down) return Gesture::Pause;
            start=now;
            pending=true;
        }
        if (now-start>=holdMs) {
            pending=false;
            return Gesture::Open;
        }
        if (down) return Gesture::None;
        pending=false;
        return Gesture::Pause;
    }
};

inline int Step(int index,int count,int direction) {
    return count>0 ? (index+count+direction)%count : 0;
}
}

namespace settings::mcm {
bool OpenFieldOptions(uintptr_t menu);
void CloseFieldOptions(uintptr_t menu);
bool OverlayFromController();
bool ModsOpenForOverlay();
void BindingKey(int vk,int modifiers,bool down,bool repeat);
void BindingPad(int mask,int back,uint64_t now,bool focused);
uintptr_t LeaveModsForOverlay();
bool FieldKey(uintptr_t menu,live::Key key,bool controller=false);
bool FieldWorldLine(uintptr_t menu,std::wstring& label,std::wstring& value,std::wstring& hint);
}
