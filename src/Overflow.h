#pragma once
#include <cmath>

namespace settings::ui {
// Equipment member rows have a 50-unit pitch in the reference canvas.
// Count only complete additional rows in the space freed by the stat grid.
constexpr int MemberCapacity(float room) {
    return room>=0 && room<=512 ? 8+int(room/50.0f) : 0;
}

// Keep explicit list limits. Unbounded selectors use the base member
// layout without the extra space unlocked by the equipment stat grid.
constexpr int RosterCapacity(int desired) {
    if (desired<0 || desired>256) return 0;
    return desired ? desired : MemberCapacity(0);
}

// A stock desired count of zero leaves the list unbounded. Preserve
// narrower limits already chosen by another screen owner.
constexpr bool FitRoster(int rows,int capacity,int desired) {
    return capacity>0 && rows>capacity && rows<=256 && (desired==0 || desired>capacity);
}

// Only the stock, explicitly black thumb needs contrast against the blue
// roster. Keep custom themes, linked colors, and the original opacity.
struct ThumbColor { float rgb[3],alpha; };
constexpr bool StockThumb(ThumbColor c,int rule) {
    return rule==0 && c.alpha>0 && c.alpha<=1 && c.rgb[0]==0 && c.rgb[1]==0 && c.rgb[2]==0;
}
constexpr bool OwnsThumb(ThumbColor current,ThumbColor original) {
    return current.alpha==original.alpha && current.rgb[0]==1 && current.rgb[1]==1 && current.rgb[2]==1;
}

// EOrientation uses 0 for horizontal and 1 for vertical. Only the
// battle and reserve lists support horizontal overflow here.
constexpr bool SupportsAutoBar(int orientation,bool party) {
    return orientation==1 || (party && orientation==0);
}

// The stock horizontal list draws 100 units beyond either edge. Keep
// vertical room for the leader badge and cursor. The negative trailing
// padding overlaps adjacent slots, so split that overlap at the boundary.
struct PartyBounds { float left,top,right,bottom; };
constexpr PartyBounds PartyClip(PartyBounds bounds,float trailing) {
    const float allowance=trailing<0 && trailing>=-26 ? -trailing/2 : 0;
    return {0,bounds.top,bounds.right<allowance ? bounds.right : allowance,bounds.bottom};
}
constexpr bool PartyBarHidden(int visibility,int always) {
    return visibility==2 && always==0;
}

struct ScrollThumb { float width{},left{}; };
inline ScrollThumb MeasureScrollThumb(float track,int visible,int count,float offset,float maximum) {
    if (!(track>=32 && track<=4096) || visible<=0 || count<=visible || count>65535 ||
        !std::isfinite(offset) || !std::isfinite(maximum) || maximum<=0) return {};
    const float scaled=track*visible/count;
    const float width=scaled<16 ? 16 : scaled;
    const float fraction=offset<=0 ? 0 : offset>=maximum ? 1 : offset/maximum;
    return {width,(track-width)*fraction};
}

inline constexpr int partyCards=3;

// Change Party Members shows three complete cards in each panel on
// Steam 1.005. Both stock horizontal lists report DesiredCount zero.
// A negative result leaves the current layout alone.
constexpr int PartyDesiredCount(int count,int desired,int position,bool limited) {
    constexpr int cards=partyCards;
    if (count<0 || count>65535) return -1;
    if (limited && desired==cards && count<=cards) return 0;
    if (desired==0 && position==0 && count>cards) return cards;
    return -1;
}

// Position 0 hides a stock bar. Never replace a bar already placed by a
// screen owner. Revert only changes still owned by this adapter.
enum class BarChange { Keep, Show, Hide, Release };
inline BarChange Overflow(int rows,int visible,int position,bool owned) {
    if (rows<0 || rows>65535 || visible<1 || visible>65535 || position<0 || position>2)
        return BarChange::Keep;
    if (owned && position!=1) return BarChange::Release;
    if (!owned && position==0 && rows>visible) return BarChange::Show;
    if (owned && rows<=visible) return BarChange::Hide;
    return BarChange::Keep;
}
}
