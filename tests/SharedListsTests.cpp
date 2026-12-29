#include "SharedLists.h"
#include "Overflow.h"
#include "PluginContext.h"
#include <cassert>
#include <thread>
#include <cstdio>
using namespace settings;
namespace settings { void Trace(const char*,...) {} }
namespace {
RuiRowCallbacks button{};
RuiPageCallbacks events{};
int registered, removed, cursor, count, picks, closed;
std::wstring title, picked;
uint32_t flags{};
const RF_Lists* lists{};
uint64_t first{}, second{};
int Select(void*,int member,const wchar_t* id) {
    assert(member==2 && !lists->detach(first));
    picked=id;
    ++picks;
    return RF_SELECT_ITEM;
}
uint64_t Add(const wchar_t* name,const RF_ListItem* items,unsigned n,bool keep=true) {
    mcm::Mod plugin;
    plugin.id=name;
    mcm::PluginContext registration(plugin);
    RF_ListSpec spec{sizeof spec, RF_PARTY_LIST,items,n,Select,nullptr};
    auto token=lists->attach(&spec);
    if (keep) registration.Commit();
    return token;
}
}

int main() {
    using namespace settings::ui;
    static_assert(RosterCapacity(0)==8 && RosterCapacity(6)==6 && RosterCapacity(11)==11);
    static_assert(RosterCapacity(-1)==0 && RosterCapacity(257)==0);
    static_assert(!FitRoster(8,RosterCapacity(0),0) && FitRoster(9,RosterCapacity(0),0));
    static_assert(!FitRoster(6,RosterCapacity(6),0) && FitRoster(7,RosterCapacity(6),0));
    static_assert(MemberCapacity(175)==11 && MemberCapacity(149)==10);
    static_assert(MemberCapacity(-1)==0 && MemberCapacity(0)==8);
    static_assert(!FitRoster(11,11,0) && FitRoster(12,11,0));
    static_assert(FitRoster(7,4,0) && FitRoster(7,4,6) && !FitRoster(7,4,3));
    static_assert(!FitRoster(7,0,0) && !FitRoster(257,11,0) && !FitRoster(7,4,-1));
    constexpr ThumbColor black{{0,0,0},1}, white{{1,1,1},1}, blue{{0,.3f,1},.4f};
    static_assert(StockThumb(black,0) && !StockThumb(black,1) && !StockThumb(blue,0));
    static_assert(!StockThumb({{0,0,0},0},0) && OwnsThumb(white,black));
    static_assert(!OwnsThumb(blue,black) && !OwnsThumb({{1,1,1},.5f},black));
    const auto start=MeasureScrollThumb(450,2,3,-1,225);
    const auto middle=MeasureScrollThumb(450,2,3,112.5f,225);
    const auto end=MeasureScrollThumb(450,2,3,260,225);
    assert(start.width==300 && start.left==0 && middle.left==75 && end.left==150);
    assert(MeasureScrollThumb(450,3,3,0,0).width==0);
    assert(MeasureScrollThumb(450,2,3,0,0).width==0);
    assert(MeasureScrollThumb(450,2,3,NAN,225).width==0);
    assert(MeasureScrollThumb(450,2,256,100,100).left==434);
    constexpr auto clipped=PartyClip({100,100,100,100},-26);
    static_assert(clipped.left==0 && clipped.right==13 && clipped.top==100 && clipped.bottom==100);
    static_assert(PartyClip(clipped,-26).right==13 && PartyClip(clipped,0).right==0);
    static_assert(PartyClip({0,5,2,6},-26).right==2);
    static_assert(PartyBarHidden(2,0) && !PartyBarHidden(0,0) && !PartyBarHidden(2,1));
    static_assert(SupportsAutoBar(0,true) && !SupportsAutoBar(0,false));
    static_assert(SupportsAutoBar(1,true) && SupportsAutoBar(1,false));
    static_assert(!SupportsAutoBar(2,true) && !SupportsAutoBar(255,false));
    for (int n : {0,1,3,4,8,100}) {
        const int target=PartyDesiredCount(n,0,0,false);
        assert(target==(n>3 ? 3 : -1));
        if (target>0) assert(Overflow(n,target,0,false)==BarChange::Show);
        assert(PartyDesiredCount(n,3,1,true)==(n<=3 ? 0 : -1));
        assert(PartyDesiredCount(n,3,1,false)==-1);
    }
    static_assert(PartyDesiredCount(8,0,2,false)==-1);
    static_assert(PartyDesiredCount(8,2,0,false)==-1);
    static_assert(PartyDesiredCount(3,5,1,true)==-1);
    static_assert(PartyDesiredCount(65536,0,0,false)==-1);
    for (int n : {0,1,12,13,100,256}) {
        assert(Overflow(n,12,0,false)==(n>12 ? BarChange::Show : BarChange::Keep));
        assert(Overflow(n,12,1,true)==(n>12 ? BarChange::Keep : BarChange::Hide));
        assert(Overflow(n,12,2,false)==BarChange::Keep);
    }
    assert(Overflow(100,0,0,false)==BarChange::Keep);
    assert(Overflow(9,10,2,true)==BarChange::Release);
    assert(!RF_GetLists(RF_LISTS_V1));
    RuiApi api{};
    api.register_row=[](const RuiRowSpec* spec,RuiRow* handle) {
        ++registered;
        button=spec->cb;
        *handle=21;
        return RUI_OK;
    };
    api.unregister_row=[](RuiRow handle) { assert(handle==21); ++removed; return RUI_OK; };
    api.open_page=[](RuiRow row,uint32_t,const RuiPageCallbacks* cb,RuiPage* handle) {
        assert(row==21);
        events=*cb;
        *handle=45;
        return RUI_OK;
    };
    api.set_page_rows=[](RuiPage handle,const RuiPageRow* rows,int n,int focus) {
        assert(handle==45 && n>0 && focus>=0 && focus<n);
        count=n;
        cursor=focus;
        title=rows[focus].title;
        flags=rows[focus].flags;
        return RUI_OK;
    };
    api.set_page_info=[](RuiPage,const wchar_t*,const wchar_t*) { return RUI_OK; };
    api.close_page=[](RuiPage handle) {
        ++closed;
        events.on_close(events.user,handle);
        return RUI_OK;
    };
    ui::ConnectLists(&api);
    lists=RF_GetLists(RF_LISTS_V1);
    assert(lists && !RF_GetLists(3));
    std::wstring ids[RF_LIST_MAX];
    RF_ListItem items[RF_LIST_MAX]{};
    for (int i=0;i<RF_LIST_MAX;++i) {
        ids[i]=std::to_wstring(i);
        items[i]={ids[i].c_str(),ids[i].c_str(),nullptr,L"Help",0,4};
    }
    assert(!Add(L"one",items,0) && !registered);
    first=Add(L"one",items,64);
    assert(first && registered==1 && !Add(L"one",items,1));
    {
        mcm::Mod one;
        one.id=L"one";
        mcm::PluginContext registration(one);
        RF_ListSpec bad{sizeof bad,RF_APPEARANCE_LIST,nullptr,1,Select,nullptr};
        assert(!lists->attach(&bad));
        registration.Commit();
        assert(!removed && lists->replace(first,items,64));
    }
    items[0].title=L"Other owner";
    items[1].flags=RF_ITEM_DISABLED;
    second=Add(L"two",items,36);
    assert(second && registered==1);
    button.on_press(button.user,21,2);
    assert(count==100 && cursor==0 && title==L"0");
    events.on_select(events.user,45,99);
    events.on_press(events.user,45,99);
    assert(picks==1 && picked==L"35" && cursor==99 && flags==RUI_ROW_EQUIPPED);
    events.on_press(events.user,45,65);
    events.on_press(events.user,45,100);
    assert(picks==1);
    assert(lists->replace(first,items,1));
    assert(count==37 && cursor==36 && title==L"35");
    assert(!lists->replace(first,items,RF_LIST_MAX));
    assert(lists->replace(first,items,RF_LIST_MAX-36));
    assert(count==RF_LIST_MAX && cursor==RF_LIST_MAX-1);
    events.on_member(events.user,45,1);
    assert(count==1 && flags==RUI_ROW_DIMMED);
    events.on_press(events.user,45,0);
    assert(picks==1);
    events.on_member(events.user,45,2);
    assert(count==RF_LIST_MAX && cursor==RF_LIST_MAX-1 && title==L"35");
    assert(flags==RUI_ROW_EQUIPPED);
    events.on_member(events.user,45,1);
    assert(lists->replace(first,items,2));
    events.on_member(events.user,45,2);
    assert(count==38 && cursor==37 && title==L"35");
    std::thread wrong([] { assert(!lists->detach(first)); });
    wrong.join();
    mcm::removeActions(L"one");
    assert(count==36 && !lists->detach(first) && !removed);
    assert(lists->detach(second) && removed==1 && closed==1);
    events.on_press(events.user,45,0);
    assert(picks==1);
    items[1].id=items[0].id;
    assert(!Add(L"bad",items,2));
    auto rollback=Add(L"failed",items,1,false);
    assert(rollback && !lists->detach(rollback) && registered==2 && removed==2);
    std::puts("Shared native lists passed: multiple owners, focus, member filtering, 256 rows, and cleanup");
}
