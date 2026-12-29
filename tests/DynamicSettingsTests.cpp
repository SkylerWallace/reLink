#include "../sdk/DynamicSettings.hpp"
#include "../src/SettingsTree.h"
#include <cassert>
#include <stdexcept>

namespace {
bool enabled;
int choice;
float amount = .175f;
bool Build(const std::wstring& path, rf::DynamicRows& rows) {
    if (path.empty()) return rows.Link(L"group", L"Group", L"Browse");
    if (path == L"throw") throw std::runtime_error("bad data");
    if (path == L"bad") return rows.Choice(L"x", L"x", L"", {L"x"}, 0, 0, [](int){return true;});
    if (path != L"group") return false;
    rows.Toggle(L"flag", L"Flag", L"a\n<b", enabled, false, [](bool v){enabled = v; return true;});
    rows.Choice(L"mode", L"Mode", L"", {L"One", L"Two"}, choice, 0,
        [](int v){choice = v; return true;}, true);
    rows.Number(L"amount", L"Amount", std::wstring(200, L'a'),
        rf::NumberChoices(amount, 1.f, .01, 0.f, 1.f), amount, 1.f,
        [](float v){amount = v; return true;});
    return rows.Toggle(L"fail", L"Throw", L"", false, false, [](bool)->bool {throw 1;});
}
}
int main() {
    RF_SettingsPage base{};
    base.id = L"test";
    auto api = rf::DynamicPage<Build>::Make(base, L"Settings");
    using namespace settings::mcm;
    pages::TreePage tree;
    assert(pages::Descriptor(&api.base));
    assert(tree.Load(&api, L"") && tree.view.fields.front().action);
    assert(tree.Load(&api, L"group") && tree.view.fields.size() == 4);
    const auto& slider = tree.view.fields[2];
    assert(slider.help.size() == 160 && slider.choices[slider.saved] == L"0.175");
    assert(!tree.Load(&api, L"bad") && !tree.Load(&api, L"throw"));
    assert(!api.change(L"", L"flag", 1) && !api.change(L"group", nullptr, -1));
    assert(!api.change(L"group", L"flag", 2) && !api.change(L"group", L"amount", -2));
    assert(!api.change(L"group", L"fail", 1));
    assert(api.change(L"group", L"flag", 1) && enabled);
    assert(api.change(L"group", L"mode", 1) && choice == 1);
    assert(api.change(L"group", L"amount", -1) && amount == 1.f);
    assert(api.change(L"group", L"flag", -1) && !enabled);
    assert(tree.Load(&api, L"") && !api.change(L"group", L"flag", 1));
    for (int tick=1;tick<200;++tick) {
        const float current=float(tick/100.);
        const auto steps=rf::NumberChoices(current,1.f,.01);
        assert(steps.size()==509 && steps[254]==current);
        for (int i=-254;i<=254;++i) assert(steps[254+i]==float((tick+i)/100.));
    }
    const auto precise=rf::NumberChoices(.000011f,.000001f,.000001);
    assert(precise[255]==.000012f);
    const auto custom=rf::NumberChoices(.175f,1.f,.01);
    assert(std::count(custom.begin(),custom.end(),.175f)==1);
    auto values = rf::NumberChoices(500, -500, 1);
    assert(values.size() <= 512 && values.front() == -500 && values.back() > 500);
    assert(rf::NumberChoices(0, 0, .1).empty());
    assert(rf::NumberChoices(1, 1, 1, 1, 256).size() == 256);
    assert(rf::NumberChoices(0.f, 1.f, 0).empty());
    assert(rf::NumberChoices(1., 0., .1, 0., .5).empty());
    assert(rf::NumberChoices((std::numeric_limits<int>::max)(), 0, 1).size() <= 512);
}
