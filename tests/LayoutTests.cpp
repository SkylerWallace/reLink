// Exercise the production walk with synthetic UE class and property records.
#include "rui_names.h"
#include "rui_build.h"
#include "rui_layout.h"
#include <cassert>
#include <cstdio>
#include <cstring>

namespace rui {
const BuildInfo* CurrentBuild() { return nullptr; }
const NamePool& GameNamePool() { static NamePool pool{}; return pool; }
void Log(const char*, ...) {}
bool DecodeName(const NamePool&, uint32_t, uint32_t, char*, size_t) { return false; }
}

namespace {
const char* spelling;
bool Names(uint32_t index, uint32_t, char* out, size_t size)
{
    const char* text = index == 1 ? "EndImageSet" : index == 2 ? spelling : index == 3 ? "Images" : nullptr;
    if (!text) return false;
    return std::snprintf(out, size, "%s", text) > 0;
}

struct Record {
    char data[128]{};
    template <typename T> void Put(unsigned at, T value) { std::memcpy(data + at, &value, sizeof value); }
};

void Check(const Record& root, const char* name, const char* message, uint32_t expected = 0,
           const char* path = "Images")
{
    spelling = name;
    const rui::LayoutEntry entry{"ImageSetImages", "EndImageSet", path, 0, expected};
    rui::LayoutResult info{};
    uint32_t value = 1;
    const bool ok = rui::ResolveLayout(&root, &entry, 1, &value, Names, &info);
    std::puts(info.status);
    assert(ok == (expected != 0) && value == expected && std::strstr(info.status, message));
    assert(info.first_missing == (ok ? -1 : 0));
}
}

int main()
{
    Record window, cls, field, base;
    window.Put(0x10, &cls);
    cls.Put(0x18, 1);
    cls.Put(0x58, 0x120);
    Check(window, nullptr, "no property Images, classes=1 decoded=0 unreadable=0 undecodable=0");
    cls.Put(0x50, &field);
    field.Put(0x28, 2);
    field.Put(0x38, 1);
    field.Put(0x3c, 16);
    field.Put(0x4c, 0x108);
    Check(window, "Images", "all equal", 0x108);
    Check(window, "images", "case match EndImageSet.Images=images", 0x108);
    Check(window, "IMAGES", "Images=IMAGES", 16, "Images:size");
    Check(window, "Images_0", "no property Images, classes=1 decoded=1");
    Check(window, nullptr, "undecodable=1");
    field.Put(0x4c, 0x118);
    Check(window, "iMages", "outside its owner");
    field.Put(0x4c, 0x108);
    Record duplicate = field;
    duplicate.Put(0x28, 3);
    field.Put(0x20, &duplicate);
    Check(window, "images", "ambiguous property Images");
    field.Put(0x20, &field);
    Check(window, "Other", "field limit reached");
    field.Put(0x20, uintptr_t{0});
    base = cls;
    base.Put(0x18, 0);
    cls.Put(0x50, uintptr_t{0});
    cls.Put(0x40, &base);
    Check(window, "iMaGeS", "Images=iMaGeS", 0x118, "Images:end");
    Check(window, "Other", "classes=2 decoded=1");
}
