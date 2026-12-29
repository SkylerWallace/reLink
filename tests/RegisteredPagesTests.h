#pragma once
#include "../src/SettingsTree.h"
#include <cassert>

namespace native_test {
inline int enabled=1,quality=0,actions{},reads{};
inline bool fail{};
inline int Read(int* values,uint32_t count) {
    assert(count==2);
    ++reads;
    values[0]=enabled;
    values[1]=quality;
    return 1;
}
inline int Save(const int* old,const int* next,uint32_t count) {
    assert(count==2);
    if (fail || old[0]!=enabled || old[1]!=quality) return 0;
    enabled=next[0];
    quality=next[1];
    return 1;
}
inline int Run(int choice,const wchar_t* folder,wchar_t*,uint32_t) {
    if (choice==-1) return 0;
    assert(choice==1 && folder && !wcscmp(folder,L"chosen"));
    ++actions;
    return 1;
}
inline constexpr const wchar_t* choices[]={L"Off",L"On",L"Now"};
inline constexpr RF_PageField fields[]={
    {L"enabled",L"Enabled",L"Enable it.",RF_PAGE_TOGGLE,choices,2,0},
    {L"quality",L"Quality",L"Restart to apply.",RF_PAGE_DROPDOWN|RF_PAGE_RESTART,choices,2,0},
    {L"run",L"Run",L"Choose a directory.",RF_PAGE_DROPDOWN|RF_PAGE_TITLE_LAST,choices,3,0,Run,2,4}
};
inline constexpr RF_SettingsPage page{sizeof(RF_SettingsPage),RF_SETTINGS_PAGE_V1,L"owned",
    L"Owned",L"Test page.",L"Test",L"1",L"tools",fields,2,3,Read,Save};

inline void Check() {
    using namespace settings::mcm;
    RF_SettingsPageV2 provider{page,L"Gear",
        [](const wchar_t* path,RF_EmitRow emit,void* ctx) {
            if (*path==L'@') {
                const wchar_t* icons[]={nullptr,L"native:U_Icon_Materia_Blue"};
                RF_IconSearchRow rich{{L"slot",L"Slot",L"Pick",RF_NODE_ICON_SEARCH,2,choices,0,0,0},icons};
                return emit(ctx,&rich.base);
            }
            RF_TreeRow row{L"item",L"Item",L"Select",RF_NODE_LINK};
            if (*path) row={L"flag",L"Flag",L"Change",RF_NODE_CHECK,2,choices,0,1,1};
            if (*path==L'?') row.saved=row.count;
            if (*path==L'-') row.active=0;
            if (*path==L'+') row.count=3;
            emit(ctx,&row);
            if (*path==L'!') emit(ctx,&row);
            return RF_TREE_OK | RF_TREE_RESET | (*path==L'#' ? 4 : 0);
        },[](const wchar_t*,const wchar_t*,int){return 1;},nullptr};
    provider.base.size=sizeof(provider);
    provider.base.version=RF_SETTINGS_PAGE_V2;
    assert(pages::Descriptor(&provider.base));
    pages::TreePage tree;
    assert(tree.Load(&provider,L"@") && tree.view.fields[0].choiceIcons[1]==L"native:U_Icon_Materia_Blue");
    assert(tree.Load(&provider,L"") && tree.view.fields.front().action);
    assert(tree.Load(&provider,L"item") && tree.reset && tree.view.fields.front().saved==1);
    assert(!tree.Load(&provider,L"!") && tree.path==L"item");
    // Reject bad indices, unreported pending changes, a third checkbox
    // choice, and unknown flags without replacing the working snapshot.
    for (auto path : {L"?", L"-", L"+", L"#"}) {
        assert(!tree.Load(&provider,path));
        assert(tree.path==L"item" && tree.reset && tree.view.fields.front().saved==1);
    }
    RF_StyledSettingsPage styled{provider,[](const wchar_t* path,const wchar_t*,RF_RowStyle* out) {
        out->icon=*path==L'%' ? L"../bad" : L"native:U_Icon_Chara_00";
        if (*path) out->flags=*path==L'~' ? 8 : RF_ROW_LIVE | RF_ROW_DIVIDER_BEFORE | RF_ROW_SWITCH;
        if (*path==L'@') out->flags=RF_ROW_SWITCH;
    }};
    styled.base.base.size=sizeof(styled);
    styled.base.pending=[](){return 0;};
    assert(pages::Descriptor(&styled.base.base));
    assert(tree.Load(&styled.base,L"") && tree.view.fields[0].labelIcon==L"native:U_Icon_Chara_00");
    assert(tree.Load(&styled.base,L"item") && tree.view.fields[0].apply==Apply::Live);
    assert(tree.view.fields[0].dividerBefore && tree.view.fields[0].presentation==Presentation::Switch);
    assert(!tree.Load(&styled.base,L"@"));
    for (auto invalid : {L"-",L"%",L"~"}) assert(!tree.Load(&styled.base,invalid));
    RF_TabbedSettingsPage tabbed{styled,[](const wchar_t*){return 1;}};
    auto& api=tabbed.base.base;
    api.base.size=sizeof(tabbed);
    api.describe=[](const wchar_t* path,RF_EmitRow emit,void* ctx) -> int {
        RF_TreeRow a{L"audio",L"Sound",L"Levels",RF_NODE_LINK};
        RF_TreeRow b{L"display",L"Display",L"Graphics",RF_NODE_LINK};
        if (*path==L'm') b={L"toggle",L"Enabled",L"Enable",RF_NODE_CHECK,2,choices};
        emit(ctx,&a);
        if (*path!=L's') emit(ctx,&b);
        return RF_TREE_OK;
    };
    assert(pages::Descriptor(&api.base) && tree.Load(&api,L"") && tree.tabs);
    assert(tree.view.fields.front().column==ActionKind::Page);
    assert(tree.ChildPath(0)==L"audio" && !tree.view.fields.front().labelIcon.empty());
    tabbed.base.style=nullptr;
    assert(tree.Load(&api,L"config") && tree.tabs && tree.ChildPath(1)==L"config/display");
    assert(tree.view.fields.front().labelIcon.empty());
    assert(tree.Load(&api,L"mixed") && !tree.tabs);
    assert(tree.Load(&api,L"single") && !tree.tabs);
    tabbed.tabs=nullptr;
    assert(!pages::Descriptor(&api.base));
    styled.style=nullptr;
    assert(!pages::Descriptor(&styled.base.base));
    auto check=fields[0];
    check.flags|=RF_PAGE_CONFIRM_NONDEFAULT;
    assert(pages::MakeField(check,true).confirmNondefault);
    check.flags|=RF_PAGE_CHECKBOX;
    assert(pages::MakeField(check,true).presentation==Presentation::Checkbox);
    check.flags=RF_PAGE_DROPDOWN|RF_PAGE_RADIO;
    assert(pages::MakeField(check,true).presentation==Presentation::Radio);
    auto button=fields[2];
    button.flags=RF_PAGE_DROPDOWN|RF_PAGE_BUTTON;
    button.count=1;
    button.folderMask=button.immediateMask=0;
    assert(pages::MakeField(button,true).presentation==Presentation::Button);
    assert(pages::MakeField(button,true).column==ActionKind::Apply);
    auto folder=button;
    folder.flags|=RF_PAGE_OPEN_FOLDER;
    assert(pages::MakeField(folder,true).column==ActionKind::Folder);
    folder=fields[2];
    folder.folderMask=4;
    assert(pages::MakeField(folder,true).column==ActionKind::Folder);
    assert(pages::MakeField(folder,false).column==ActionKind::None);
    static int buttonCalls{};
    button.action=[](int index,const wchar_t*,wchar_t*,uint32_t) {
        if (index==0) ++buttonCalls;
        return 0;
    };
    auto item=pages::MakeField(button,true);
    assert(pages::Action(item,button,-1,nullptr) && !buttonCalls);
    assert(pages::Action(item,button,0,nullptr) && buttonCalls==1);
    auto bad=page;
    RF_PageField invalid[]={fields[0],fields[1],fields[2]};
    invalid[0].flags|=RF_PAGE_OPEN_FOLDER;
    bad.fields=invalid;
    assert(!pages::Register(&bad));
    bad=page;
    bad.version=2;
    assert(!pages::Register(&bad));
    bad=page;
    bad.id=L"framework";
    assert(!pages::Register(&bad));
    bad=page;
    bad.preferences=3;
    assert(!pages::Register(&bad));
    assert(pages::Register(&page) && !pages::Register(&page) && !reads);
    Registry mods;
    pages::Add(mods);
    assert(mods.size()==1 && reads==1 && mods[0].id==L"@owned");
    bad=page;
    bad.id=L"late";
    assert(!pages::Register(&bad));
    auto field=mods;
    pages::Actions(field,false);
    assert(field[0].fields.back().choices.size()==2);
    pages::Actions(mods,true);
    auto& mod=mods[0];
    auto& action=mod.fields[2];
    assert(action.action && action.choices.size()==3 && action.Immediate(2));
    assert(action.column==ActionKind::Folder && mod.fields.front().column==ActionKind::None);
    auto cancel=[](std::wstring&){return std::wstring{};};
    auto pick=[](std::wstring&){return std::wstring(L"chosen");};
    assert(pages::Save(mod,2,1,cancel) && !actions);
    assert(pages::Save(mod,2,1,pick) && actions==1);
    assert(!pages::Save(mod,0,3,pick));
    fail=true;
    assert(!pages::Save(mod,0,0,pick) && mod.fields[0].saved==1);
    fail=false;
    assert(pages::Save(mod,1,1,pick) && quality);
    assert(pages::Save(mod,-1,0,pick) && !enabled && !quality && actions==1 && action.saved==1);
}
}
