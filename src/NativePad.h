#pragma once
#include <windows.h>
#include <xinput.h>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <cstdint>
#include <cstring>

namespace settings::ui {
// Slate supplies FNames and normalized values. Keep physical controls in
// the existing pad format so both input sources share cursor and menu logic.
inline XINPUT_GAMEPAD MappedPad(XINPUT_GAMEPAD pad,bool acceptRight) {
    if (acceptRight) {
        constexpr WORD pair=XINPUT_GAMEPAD_A|XINPUT_GAMEPAD_B;
        const auto face=pad.wButtons&pair;
        if (face && face!=pair) pad.wButtons^=pair;
    }
    return pad;
}

struct NativePad {
    enum Axis { None, LX, LY, RX, RY, LT, RT };
    struct Control {
        uint64_t name{};
        Axis axis{};
        WORD button{};
        bool held{}, blocked{}, forwarded{};
    };
    Control controls[48]{};
    XINPUT_GAMEPAD pad{};
    int owner=-1;
    uint64_t last{};

    static Control Decode(uint64_t name,const char* key) {
        static constexpr const char* axes[]{"LeftX","LeftY","RightX","RightY","LeftTriggerAxis","RightTriggerAxis"};
        static constexpr const char* buttons[]{
            "DPad_Up","DPad_Down","DPad_Left","DPad_Right","Special_Right","Special_Left",
            "LeftThumbstick","RightThumbstick","LeftShoulder","RightShoulder",nullptr,nullptr,
            "FaceButton_Bottom","FaceButton_Right","FaceButton_Left","FaceButton_Top"
        };
        if (!std::strncmp(key,"Gamepad_",8)) {
            key+=8;
            for (unsigned i=0;i<std::size(axes);++i)
                if (!std::strcmp(key,axes[i])) return {name,Axis(i+1)};
            for (unsigned i=0;i<std::size(buttons);++i)
                if (buttons[i] && !std::strcmp(key,buttons[i])) return {name,None,WORD(1u<<i)};
        }
        return {name};
    }

    bool Recent(uint64_t now) const { return owner>=0 && now-last<2000; }

    void Update(Control& key,float value) {
        const auto stick=SHORT(std::clamp(value,-1.f,1.f)*32767.f);
        const auto trigger=BYTE(std::clamp(value,0.f,1.f)*255.f);
        switch (key.axis) {
        case LX: pad.sThumbLX=stick; break;
        case LY: pad.sThumbLY=stick; break;
        case RX: pad.sThumbRX=stick; break;
        case RY: pad.sThumbRY=stick; break;
        case LT: pad.bLeftTrigger=trigger; break;
        case RT: pad.bRightTrigger=trigger; break;
        default:
            if (value) pad.wButtons|=key.button;
            else pad.wButtons&=WORD(~key.button);
        }
        if (key.axis==LT || key.axis==RT) key.held=trigger>XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
        else if (key.axis==None) key.held=value!=0;
        else key.held=std::abs(int(stick))>((key.axis==LX || key.axis==LY) ?
            XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE : XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
    }

    // Release each captured control independently. Stick drift cannot
    // prolong a button capture, and a held repeat cannot become a new press.
    bool Consume(Control& key,bool capture) {
        const bool eat=capture || key.blocked;
        key.blocked=eat && key.held;
        return eat;
    }
};
}
