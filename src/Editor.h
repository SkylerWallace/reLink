#pragma once
#include "Libraries.h"
#include "SettingRows.h"
#include "SettingsTree.h"
#include "Menu.h"
#include "Widgets.h"
#include "ReportDisplay.h"
#include "Hotkeys.h"

namespace settings::mcm {
// Native controls are borrowed only for the lifetime of this Options menu.
// The game's underlying category and option data are never edited.
bool RefreshCategories(uintptr_t owner);
void ConfirmEdit(uintptr_t owner, int index);
struct Editor {
    Registry mods;
    int selected{};
    uintptr_t header[4]{}, notice{};
    ui::FieldHelp helpStrip;
    ui::Footer shortcut;
    ui::SplitPreview split;
    struct LongLabel { uintptr_t cell; int row; std::wstring full; };
    std::vector<LongLabel> longLabels;
    bool RowLabel(uintptr_t cell,int row,const std::wstring& label);
    void TrackLabel();
    ui::TabStrip tabs;
    bool SelectTab(int index);
    bool WorldLine(std::wstring& label,std::wstring& value,std::wstring& hint) const;
    ui::SearchBar search;
    bool ClearSearch();
    bool lightBackground{},fieldMode{};
    bool FieldKey(int move,int side,bool enter);
    void Hints(bool open);
    void SetController(bool active);
    bool UsingController() const { return controller; }
    float inset{};
    ui::ScrollRegion scroll;
    Edit edit;
    uintptr_t menu{}, listPanel{}, list{}, title{}, titlePanel{}, popup{}, choices{}, gaugePanel{}, gauge{};
    int stockCount{};
    bool visible{}, busy{}, failed{};
    bool Prepare(uintptr_t owner, uintptr_t options);
    bool Open(int count, int index);
    bool Close();
    void Option(const Event& event);
    bool Defaults(bool all = false);
    bool Adjust(int steps);
    bool Key(const char* name, bool repeat);
    bool Finish(bool save);
    hotkeys::Capture capture;
    bool Capturing() const { return visible && edit.Active() && mode==Mode::Capture; }
    void BindingResult(int code);
    bool Typing() const { return visible && !busy && edit.Active() && mode==Mode::Input; }
    bool SearchKeyboard();
    bool Text(wchar_t c);
    bool Back();
    bool Nested() const { return !parents.empty(); }
    bool AddDisabled() const { return mode == Mode::Directory && libraries.adding; }

private:
    enum class Mode { Value, ConfirmAll, ConfirmValue, Restart, Directory, Input, Capture };
    std::wstring bindingLabel,bindingWarning;
    bool controller{};
    void SliderHints();
    report::FrameSample reportStart;
    SettingRows rows;
    pages::TreePage tree;
    pages::TreePage tabLinks;
    size_t tabDepth{};
    std::vector<std::wstring> tabFocus;
    int VisibleRows() const;
    void LayoutTabs(const Mod& mod,const std::wstring& active={});
    struct Parent {
        SettingRows rows;
        pages::TreePage tree;
        int focus;
        float offset;
        std::wstring label;
    };
    std::vector<Parent> parents;
    Mod joined;
    std::wstring clientPrompt;
    void UpdateJoinedView();
    bool ChangeManagement(int row,int value,std::wstring& error);
    Mod& Current() { return tree.api ? tree.view : (joined.provider || joined.client || joined.fixedStartup) ? joined : mods[selected]; }
    const Mod& Current() const { return tree.api ? tree.view : (joined.provider || joined.client || joined.fixedStartup) ? joined : mods[selected]; }
    bool CanReset(bool all) const;
    bool Navigate(int key);
    bool ShowPage(int key);
    bool Change(int row,int value,bool all,bool restore);
    std::wstring Caption() const;
    bool WriteHeading(bool banner=false) const;
    bool restoring{};
    ValuePopup input;
    float searchTop{};
    bool longChoices{};
    static constexpr int popupRows=6;
    int firstChoice{};
    ui::ChoiceBar choiceBar;
    bool ShowChoices();
    bool MoveChoice(int target);
    void CloseChoices();
    bool Relayout(int key);
    bool RefreshInput(int select=-1);
    bool InputCommand();
    void Artwork(int key);
    std::wstring artwork;
    LibraryPage libraries;
    bool DirectoryEdit(int row, int choice, bool confirm, bool save);
    Mode mode{};
    int focused{}, requested{}, radioChoice{};
    bool resetAll{};
    const Field& ActiveField() const;
    bool Begin(int row, Mode next = Mode::Value);
    bool DrawSlider(int previous = -1);
    bool Render(const Event& event);
};
}
