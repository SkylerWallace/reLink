#pragma once
#include "../sdk/OverlayInput.h"
#include "../sdk/OverlayUI.h"
#include <algorithm>
#include <cmath>

namespace settings::ui {
    // All movement is in logical display units. Never move the OS cursor.
    struct ControllerCursor
    {
        static constexpr unsigned confirm = 0x1000, back = 0x2000, context = 0x4000;
        static constexpr unsigned rightThumb = 0x0080;
        float x{}, y{}, scroll{};
        bool horizontal{}, positioned{}, armed{}, visible{}, click{}, right{}, middle{}, close{};

        unsigned Buttons() const
        {
            return (click ? RF_POINTER_PRIMARY : 0) | (right ? RF_POINTER_SECONDARY : 0) |
                   (middle ? RF_POINTER_MIDDLE : 0);
        }

        bool Frame(const RF_OverlayPad& pad, const RF_OverlayView& view, RF_OverlayPointer& out, int32_t* wheelX = nullptr)
        {
            if (wheelX) *wheelX = 0;
            if (!view.focused || !std::isfinite(view.width) || !std::isfinite(view.height) ||
                view.width < 1 || view.height < 1 || !std::isfinite(view.seconds)) return false;
            if (!positioned) {
                x = view.width * .5f;
                y = view.height * .5f;
                positioned = true;
            }
            if (view.center && !Buttons() && std::isfinite(view.centerX) && std::isfinite(view.centerY)) {
                x = view.centerX;
                y = view.centerY;
            }
            const auto before = Buttons();
            const int wheel = Update(pad, view.width, view.height, view.seconds, wheelX != nullptr);
            if (wheelX && horizontal) *wheelX = wheel;
            if (close) return false;
            const auto down = Buttons();
            out = {x, y, horizontal ? 0 : wheel, visible, pad.connected, down, down & ~before, before & ~down};
            return true;
        }

        // Start with a released pad even if Confirm opened the menu.
        int Update(const RF_OverlayPad& pad, float width, float height, float seconds, bool allowHorizontal)
        {
            if (!pad.connected || width < 1 || height < 1)
            {
                armed = visible = click = right = middle = false;
                scroll = 0;
                return 0;
            }
            const float lx = pad.leftX, ly = pad.leftY;
            const float length = std::sqrt(lx * lx + ly * ly);
            const float stick = std::clamp((length - 8000.f) / 24767.f, 0.f, 1.f);
            // Choose one axis so a diagonal tilt cannot move both scrollbars.
            const bool useX = allowHorizontal && std::abs(int(pad.rightX)) > std::abs(int(pad.rightY));
            if (horizontal != useX) scroll = 0;
            horizontal = useX;
            const float axis = float(horizontal ? pad.rightX : pad.rightY);
            const float wheel = std::clamp((std::abs(axis) - 9000.f) / 23767.f, 0.f, 1.f);
            visible = true;
            if (!armed)
            {
                armed = !(pad.buttons & (confirm | back | context | rightThumb)) && !stick && !wheel;
                return 0;
            }
            close = (pad.buttons & back) != 0;
            click = !close && (pad.buttons & confirm) != 0;
            right = !close && (pad.buttons & context) != 0;
            middle = !close && (pad.buttons & rightThumb) != 0;
            const float dt = std::clamp(seconds, 0.f, .05f);
            if (stick)
            {
                const float speed = height * (.16f * stick + 1.04f * stick * stick);
                const float distance = dt * speed * (1.f - .78f * pad.leftTrigger / 255.f);
                x += distance * lx / length;
                y -= distance * ly / length;
            }
            x = std::clamp(x, 0.f, width - 1);
            y = std::clamp(y, 0.f, height - 1);
            if (!wheel || (axis < 0) != (scroll < 0)) scroll = 0;
            scroll += std::copysign(wheel * 12.f * dt, axis);
            const int steps = int(scroll);
            scroll -= steps;
            return steps;
        }
    };
}
