#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "KeyboardHints.h"
#include "MenuKeys.h"
#include "Settings.h"
#include "Widgets.h"
#include "rebirth_addr.h"

namespace settings::ui {
namespace {
using namespace settings::hotkeys;
namespace ue = rebirth_addr;

// Only executable references and validated layout metadata survive a dispatch.
const mcm::KeyboardLayout& Layout() {
    static const auto layout=[] {
        const auto found=mcm::FindKeyboardLayout();
        if (!found.format) Trace("Keyboard icons unavailable: formatter=%d string release=%d",
                                 !!found.format,!!found.release);
        if (!found.table) Trace("Keyboard warnings unavailable: Options layout or binding table");
        return found;
    }();
    return layout;
}

bool Copy(Obj source,void* dest,size_t bytes) {
    return source && ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(source),dest,bytes,nullptr);
}

struct GameString {
    Obj data;
    int count,capacity;

    std::wstring Text() const {
        wchar_t text[192];
        if (count<2 || count>192 || capacity<count || !Copy(data,text,count*sizeof(wchar_t)) ||
            text[count-1] || std::wmemchr(text,0,count-1)) return {};
        return {text,size_t(count-1)};
    }
};

// Only the formatter and GetString outputs belong to us. Input strings and
// row labels are borrowed. Release even an unusable result on the game thread.
struct Output {
    GameString value{};
    ~Output() {
        if (value.data) reinterpret_cast<void(*)(Obj)>(Layout().release)(value.data);
    }
};

std::wstring Localize(const std::wstring& key) {
    if (!Layout().release || key.empty()) return {};
    int cursor{};
    const auto api=ue::live_find_instance("EndMenuAPI","Default__EndMenuAPI",cursor);
    const int n=int(key.size()+1);
    struct Params { GameString input; Output result; } args{{Obj(key.c_str()),n,n},{}};
    static_assert(sizeof(Params)==32);
    if (!api || !Invoke(api,"EndMenuAPI","GetString",&args,sizeof args)) return {};
    return args.result.value.Text();
}

struct Array {
    Obj data;
    int count,capacity;
    bool Valid(int limit) const {
        return data && count>0 && count<=capacity && capacity<=limit;
    }
};

// UE4 sparse Options map. Only traverse dense maps. The renderer validates
// the pair stride, the array offset, and the item stride at discovery.
bool KeyboardRows(Obj map,Array& result) {
    Array pairs{};
    int holes{};
    if (!Copy(map,&pairs,sizeof pairs) || !pairs.Valid(64) ||
        !Copy(map+0x34,&holes,sizeof holes) || holes) return false;
    for (int i=0;i<pairs.count;++i) {
        const auto pair=pairs.data+i*48;
        uint8_t category{};
        if (!Copy(pair,&category,1)) return false;
        if (category!=6) continue;
        if (result.data || !Copy(pair+24,&result,sizeof result) || !result.Valid(256)) return false;
    }
    return result.data!=0;
}

struct Row {
    uint8_t kind,id;
    uint8_t padding[6];
    GameString label;
};

// Snapshot both keyboard slots just for this confirmation. Never ask the
// native editor to enter capture mode or retain its live options array.
bool FindActions(Obj menu,int code,int& matches,std::wstring& first) {
    const auto& layout=Layout();
    Array rows{};
    Obj data{};
    if (!IsA(menu,"EndMainOptionsMenu") || !KeyboardRows(menu+layout.options,rows) ||
        !Copy(layout.table,&data,sizeof data) || !data) return false;
    constexpr int stride=240,limit=142; // The mapper returns 142 for unsupported IDs.
    uint8_t keys[2][stride],modifiers[2][stride];
    if (!Copy(data+464,keys,sizeof keys) || !Copy(data+1424,modifiers,sizeof modifiers)) return false;
    const auto indexOf=reinterpret_cast<uint8_t(*)(uint8_t)>(layout.mapper);
    for (int i=0;i<rows.count;++i) {
        Row row{};
        if (!Copy(rows.data+i*104,&row,sizeof row)) return false;
        if (row.kind!=3) continue;
        const auto key=row.label.Text();
        if (key.rfind(L"$menu_options_keyboard_action_",0)!=0) return false;
        const auto index=indexOf(row.id);
        if (index>=limit) continue;
        if (MatchesKeyboard(code,{keys[0][index],modifiers[0][index]},
                                 {keys[1][index],modifiers[1][index]})) {
            if (!matches) first=key;
            ++matches;
        }
    }
    return true;
}
}

std::wstring KeyboardWarning(Obj menu,int code) {
    if (code<=0 || code>255 || !Layout().table) return {};
    int matches{};
    std::wstring first;
    if (!FindActions(menu,code,matches,first)) {
        Trace("Keyboard warning skipped: invalid live Options data");
        return {};
    }
    if (!matches) return {};
    const auto action=Localize(first);
    if (action.empty()) Trace("Keyboard warning: action translation unavailable");
    return Warning(matches,action);
}

std::wstring KeyboardLabel(Obj text,int code,const std::wstring& fallback) {
    if (!code || !Layout().format) return fallback;
    const auto font=Property(text,"Font");
    if (!IsA(font,"EndFont")) return fallback;
    const auto format=reinterpret_cast<GameString*(*)(Obj,GameString*,uint8_t,uint8_t)>(Layout().format);
    return Keycaps(code,fallback,[&](uint8_t vk) -> wchar_t {
        Output out;
        if (format(font,&out.value,vk,0)!=&out.value) return 0;
        const auto glyph=out.value.Text();
        return glyph.size()==1 && glyph.front()>=0xE000 && glyph.front()<=0xF8FF ? glyph.front() : 0;
    });
}
}
