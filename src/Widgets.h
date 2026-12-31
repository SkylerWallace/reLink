#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "BlueprintEvents.h"
#include "CommandLookup.h"
#include "Overflow.h"

namespace settings::report { struct FrameSample; }
namespace settings::mcm { struct Mod; enum class Presentation; enum class ActionKind; }

// Game-thread only. Objects are borrowed for the current UI dispatch.
namespace settings::ui {
using Obj = uintptr_t;

// Vertical positions from EEndMenuScrollBarPosition.
enum class ScrollSide : uint8_t { Right = 1, Left = 2 };

// Borrow a vertical EndVirtualScrollBox for one screen. The game handles
// scrolling, row recycling, input, and rendering its own scrollbar.
struct ScrollRegion {
    Obj list{};
    int desired{};
    uint8_t position{};
    struct Margin { float left, top, right, bottom; } bounds{};
    bool Fit(Obj widget, int rows, int capacity, ScrollSide side);
    bool Restore();
    bool Offset(float& value) const;
    void Resume(float value) const;
    void Snap(bool end) const;
    void Report(int index) const;
};

// Options uses a 1920 x 1080 design canvas. Keep the last glyph group
// aligned with the stock guide and grow the shaded strip to the left.
struct FooterLayout {
    static constexpr float right = 1860.f, top = 1013.f, scale = .88f;
    float width;
    float Left() const { return right - width * scale; }
    float StripLeft() const { return Left() - 54.f; }
    // Only the full-screen cursor guide has no help strip on its left.
    static FooterLayout Fit(float measured,bool cursor=false) {
        const float limit=cursor ? 1680.f : 970.f;
        return {measured > 0 && measured < limit ? measured : limit};
    }
};
// EndListBox owns choice input. The Options virtual list owns the scrollbar.
struct ChoiceBar {
    Obj owner{},bar{};
    void Draw(Obj list,Obj cell,int first,int shown,int total,float rowHeight);
    void Clear();
};
// The focused native list keeps its navigation while this field receives text.
struct SearchBar {
    Obj panel{}, value{}, count{}, caret{}, clear{};
    static constexpr float width=620.f, height=44.f, clearWidth=44.f;
    bool Show(Obj menu, float x, float y, const wchar_t* hint, const std::wstring& query,
              int matches, int total);
    void Clear();
};
// The native Options brush includes a transparent shadow outside the
// silver frame. Keep the tint inside that frame on either kind of axis.
struct GlassLayout {
    static constexpr float inset=14.f;
    static constexpr float x=493.f, y=90.f, width=1330.f, height=116.f;
    static void InsetAxis(float& offset,float& span,bool stretched,float alignment) {
        if (stretched) {
            offset+=inset;
            span+=inset; // Far margin on stretched slots.
        } else {
            offset+=inset*(1-2*alignment);
            span-=2*inset;
        }
    }
};
struct FieldHelp {
    Obj panel{}, first{}, second{}, shade{};
    // Match the native key guide baseline. Grow a second line upwards.
    static constexpr float x=16, inset=48, width=912, lineHeight=36;
    static constexpr float top=FooterLayout::top-lineHeight;
    static constexpr float textWidth=(width-2*inset)/FooterLayout::scale;
    std::wstring label;
    void Show(Obj menu,const std::wstring& help);
    void Clear();
};
struct Footer {
    Obj text{}, shade{};
    std::wstring label;
    // Keep the device-aware navigation pair last, in stock Options order.
    // Informational rows have no Confirm action.
    void Actions(Obj menu, const wchar_t* extra = nullptr, const wchar_t* confirm = L"Confirm",
                 const wchar_t* back = L"Back") {
        std::wstring keys;
        if (extra) keys = std::wstring(extra) + L"    ";
        if (confirm) keys += std::wstring(L"<button=decide>\u00a0") + confirm + L"    ";
        keys += std::wstring(L"<button=cancel>\u00a0") + back;
        Show(menu, keys.c_str());
    }
    void Show(Obj menu, const wchar_t* keys);
    void ShowOn(Obj menu, Obj field, const wchar_t* keys,bool cursor=false);
    void Clear();
};
void Notice(Obj menu, Obj& widget, const wchar_t* label, bool light);
using Answer = void (*)(Obj, int);
bool Question(Obj menu, const wchar_t* text, const wchar_t* cancel, const wchar_t* accept, Answer answer);
bool Message(Obj menu, const wchar_t* text, const wchar_t* const* labels, int count, Answer answer);
bool InDialog(Obj menu);
void VerifyDispatcher(const char* stage = "early") noexcept;
bool Ready();
report::FrameSample SampleGameFrames() noexcept;
bool IsA(Obj object, const char* type);
bool ActorClass(Obj type,const std::wstring& expected);
bool StartBlueprintActor(const mcm::Mod& mod,Obj context);
void VisitBlueprintWorld(Obj context) noexcept;
enum class DresscodeState { NoReunion, Waiting, Present };
DresscodeState InspectDresscode(Obj context);
void LiveField(Obj context) noexcept;
bool OverlayActive();
bool NativePadDirections(unsigned& mask);
bool GamePadDirections(unsigned& mask);
bool NativeAcceptRight();
void PrepareNativePad();
void CaptureKeyboardPad(bool active);
void CaptureBinding(bool active);
bool BindingActive();
bool CreateFieldOptions(Obj owner,Obj& widget);
void RemoveFieldOptions(Obj& widget);
bool IndexFieldHud(bool restart,bool hide);
void FieldHud(Obj command,Obj options,bool hide);
void StopBlueprintActors() noexcept;
bool ScriptSettings(Obj actor,const mcm::Mod& mod);
bool ScriptEvent(Obj actor,blueprint::Event event,bool validateOnly,bool* answer=nullptr,
                 Obj before=0,Obj after=0);
Obj LegacyThumbnail(Obj meta);
bool OriginalOptions(Obj config,const std::vector<uint64_t>& keys, uint8_t* values,bool write);
bool LegacyBoolean(Obj loader,Obj config,uint64_t key,bool write,bool& value,bool* found=nullptr);
bool ConnectCommandLookup(blueprint::CommandLookup& lookup,Obj instance);
bool VerifyCommandLookup(Obj actor,Obj extension);
void DisconnectCommandLookup(blueprint::CommandLookup& lookup);
bool CommandMenuClosed(Obj actor);
bool OpenCommandMenu(Obj actor);
bool CacheCommandMenus(Obj actor,Obj controller);
bool RegisterExtension(Obj loader,Obj extension);
bool RegisterLegacy(Obj loader,Obj actor,Obj config,Obj meta,uint64_t plugin,unsigned count);
bool ScriptActor(Obj actor,Obj expectedClass,const std::string& name);
// For immediate logging. The next 16 name lookups reuse these buffers.
const char* Name(Obj object);
const char* ClassName(Obj object);
Obj Property(Obj owner, const char* property);
Obj Find(Obj userWidget, const char* name);

bool Invoke(Obj object, const char* type, const char* function, void* params, unsigned size);
bool SetText(Obj object, const wchar_t* text);
bool ReadText(Obj widget, wchar_t* value, int capacity);
bool SetHelp(Obj button, const wchar_t* text);
int ReadIcon(Obj cell);
Obj LoadMenuSprite(const wchar_t* path);
Obj LoadPreviewTexture(const std::wstring& path);
void RestoreCategoryImage(Obj cell);
bool SetCategoryImage(Obj cell, Obj icon, int index, int gear, const wchar_t* path);
void Dim(Obj text, bool dim);
enum class RowStyle { Default, Action, Heading, Muted, Held };
// Scoped to one synchronous UI operation, including nested setup callbacks.
struct WidgetBatch {
    WidgetBatch();
    ~WidgetBatch();
    WidgetBatch(const WidgetBatch&) = delete;
    WidgetBatch& operator=(const WidgetBatch&) = delete;
};

// A non-interactive native canvas inside a virtual button. The host retains
// navigation and help. Rank zero omits the number column for plain actions.
struct Bounds {
    float x{}, y{}, width{}, height{}, scale{};
    bool Contains(float px, float py) const {
        return px >= x && px < x + width && py >= y && py < y + height;
    }
};
// The native Options list retains selection while the strip changes pages.
struct TabStrip {
    static constexpr float width=1296.f, cap=60.f, span=width-2*cap, height=60.f;
    static constexpr int limit=5;
    Obj menu{},panel{},previous{},next{},clip{},thumb{},font{},leftKey{},rightKey{};
    int count{},active{};
    float offset{},target{};
    struct Item { std::wstring label,icon; };
    std::vector<Item> items;
    struct Cell {
        Obj root{},highlight{},label{},icon{};
        int index=-1;
        bool selected{};
    };
    // A fractional position can show a partial tab at both edges.
    Cell cells[limit+1]{};
    int Shown() const { return count<limit ? count : limit; }
    int Maximum() const { return count-Shown(); }
    float Pitch() const { return span/Shown(); }
    float Height() const { return height+(Maximum() ? 16.f : 0.f); }
    ScrollThumb Grip() const { return MeasureScrollThumb(span,Shown(),count,offset,float(Maximum())); }
    float Clamp(float value) const { return value<=0 ? 0 : value>=Maximum() ? float(Maximum()) : value; }
    float Reveal(int index) const {
        if (index<offset) return float(index);
        if (index+1>offset+Shown()) return float(index+1-Shown());
        return offset;
    }
    float FromGrip(float left) const {
        return Clamp(left*Maximum()/(span-Grip().width));
    }
    int Step(int delta) const { return (active+delta+count)%count; }
    int Hit(float x) const {
        if (!count || x<0 || x>=width) return -1;
        if (x<cap || x>=width-cap) return Step(x<cap ? -1 : 1);
        const int index=int(offset+(x-cap)/Pitch());
        return index<count ? index : count-1;
    }
    bool Paint(float position);
    bool Scroll(float position,bool animate);
    bool Show(Obj menu,const mcm::Mod& links,int index,bool controller,bool field);
    void Prompts(bool controller,bool field);
    void Clear();
};
struct SplitPreview {
    struct Change {
        Obj widget{},slot{},cell{};
        float layout[10]{},scale[2]{},pivot[2]{};
        void Restore();
    };
    std::vector<Change> changes;
    Obj panel{},picture{},label{},value{},help{},before{},empty{};
    static constexpr float popupShift=620.f;
    void Recycle(Obj cell);
    bool FitCell(Obj cell);
    std::wstring source;
    Obj resident{};
    std::string residentName;
    void ReleaseTexture();
    void RequestTexture(Obj texture);
    bool Open(Obj menu,const mcm::Mod& mod,const std::wstring& scope);
    bool Update(Obj menu,const mcm::Mod& mod,int index,int draft);
    void Clear(Obj menu);
};
struct WorldStrip {
    Obj panel{},label{},value{},hint{};
    float opacity{};
    bool Show(Obj command,Obj options,const std::wstring& title,const std::wstring& setting,
              const std::wstring& keys);
    void Clear(Obj options);
};
bool PaintedBounds(Obj widget, Bounds& bounds);
bool CategoryLabel(Obj text,const std::wstring& label,bool& shortened);
bool ActionValue(Obj cell,mcm::ActionKind kind,const std::wstring& caption,bool split,int dialogLine=-1);
bool SettingLabel(Obj cell,const std::wstring& label,bool split,bool& shortened);
void TrackTitle(Obj cell=0, const std::wstring& full={});
void RecycleTitle(Obj cell);

// Only accept a unique hit on a complete, ordered set of native choices.
struct OrderChoices {
    Bounds rows[3]{};
    int Hit(float x, float y) const {
        int hit = -1;
        for (int i=0; i<3; ++i) {
            const auto& row = rows[i];
            if (!(row.height > 0 && row.width > 0) ||
                (i && rows[i-1].y + rows[i-1].height > row.y)) return -1;
            if (row.Contains(x,y)) hit = i;
        }
        return hit;
    }
};
void OrderDialogClick(Obj menu, float x, float y);
bool ActionRow(Obj cell, int line, RowStyle style, int rank, const std::wstring& text,
               const wchar_t* group=nullptr, bool scrollName=false);
void FocusActionRow(Obj list, int line);
void RestoreActionRow(Obj cell);
void RestoreActionRows();
bool Visibility(Obj object, uint8_t value);
bool Count(Obj scroller, int value);
bool Refresh(Obj scroller);
bool Select(Obj scroller, int index);
bool EditorReady();
std::wstring HeaderTitle(const mcm::Mod& mod);
// Keep the nearest complete ancestors. Treat authored labels as opaque,
// including labels that happen to contain the separator.
template<class Fits>
std::wstring CompactPath(const std::vector<std::wstring>& parts,Fits fits) {
    if (parts.empty()) return {};
    for (size_t first=0;first<parts.size();++first) {
        std::wstring line=first ? L"... > " : L"";
        line+=parts[first];
        for (size_t i=first+1;i<parts.size();++i) line+=L" > "+parts[i];
        if (fits(line)) return line;
    }
    return parts.back(); // The text widget can ellipsize the leaf itself.
}
bool SetPath(Obj text,const std::vector<std::wstring>& parts,bool banner=false);
bool ShowHeader(Obj menu, const mcm::Mod& mod, Obj (&widgets)[5], bool light,bool field,bool split);
bool LabelIcon(Obj cell,const wchar_t* path,bool divider=false);
bool ChoiceIcon(Obj cell,const wchar_t* path);
void VortexBadge(Obj cell);
enum class ValueStyle { Dropdown, Folder, Toggle, Number, Text, Shortcut };
bool ControlValue(Obj cell,ValueStyle style,const std::wstring& caption,bool split);
bool Indicator(Obj cell,mcm::Presentation style,bool checked,bool popup=false);
void Preview(Obj menu,const mcm::Mod& mod,Obj& image,const std::wstring& name);
void RemoveHeader(Obj (&widgets)[5]);
Obj Child(Obj list, int index);
bool Move(Obj object, float x, float y);
bool Panel(Obj object, bool visible, float y = 0);
bool Bound(Obj list, const char* type, Obj menu, const char* setup);
}
