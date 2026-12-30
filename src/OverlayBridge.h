#pragma once
#include "../sdk/OverlayUI.h"
#include <algorithm>

namespace settings::ui::bridge {
// The V1 table is an immutable prefix. Capabilities beyond basic pointing
// are optional, and no renderer callback runs under the capture lock.
inline bool Valid(const RF_OverlayTarget* target) {
    return target && target->size>=sizeof(RF_OverlayTarget) &&
        target->version==RF_OVERLAY_TARGET_V1 && target->buttonCount &&
        target->move && target->button && target->release;
}

inline int Mouse(const RF_OverlayMouse& event) {
    if (event.kind==RF_MOUSE_DOWN ||
        (event.kind==RF_MOUSE_WHEEL && (event.wheelX || event.wheelY)))
        return RF_MOUSE_HANDOFF;
    return RF_MOUSE_SUPPRESS;
}

inline void Input(const RF_OverlayTarget& target,const RF_OverlayPointer& point,int32_t wheelX) {
    auto ctx=target.context;
    if (target.showCursor) target.showCursor(ctx,!point.visible || !target.circle);
    if (point.visible) target.move(ctx,point.x,point.y);
    const auto changed=point.pressed|point.released;
    for (uint32_t i=0;i<target.buttonCount && i<32;++i) {
        const auto bit=uint32_t(1)<<i;
        if (changed&bit) target.button(ctx,i,(point.down&bit)!=0);
    }
    if (target.wheel && (wheelX || point.wheel)) target.wheel(ctx,float(wheelX),float(point.wheel));
}

inline void Draw(const RF_OverlayTarget& target,float x,float y,float height,bool held) {
    if (!target.circle) return;
    const float scale=std::clamp(height/1080.f,.85f,3.f);
    const float radius=(held ? 8.f : 12.f)*scale;
    const uint32_t color=held ? 0xffffdc64u : 0xfff5f5f5u;
    auto ctx=target.context;
    target.circle(ctx,x,y,radius,0xc8000000u,4*scale);
    target.circle(ctx,x,y,radius,color,2*scale);
    target.circle(ctx,x,y,3*scale,0xdc000000u,0);
    target.circle(ctx,x,y,2*scale,color,0);
}
}
