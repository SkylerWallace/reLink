#include "MenuKeys.h"
#include "Settings.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "rebirth_addr.h"
#include <cstring>
#include <mutex>
#include "HookChain.h"

namespace settings::mcm {
namespace {
namespace ue = rebirth_addr;
bool InSection(uintptr_t address, size_t bytes, const char* name) {
    const auto rva = ue::rva_of(address);
    if (!rva) return false;
    const auto base = address - rva;
    const auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    const auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    auto section = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (std::strncmp(reinterpret_cast<const char*>(section->Name), name, 8)) continue;
        return rva >= section->VirtualAddress &&
               rva - section->VirtualAddress <= section->Misc.VirtualSize &&
               bytes <= section->Misc.VirtualSize - (rva - section->VirtualAddress);
    }
    return false;
}

// Only the class tables and shared slot are stable for the loaded image.
// Never retain the live Options handler, Back binding, or a widget pointer.
struct KeyLayout {
    uintptr_t image{}, equipment{}, options{};
    int slot = -1;
};
std::mutex layoutLock;
KeyLayout verified;

uintptr_t BackKey(uintptr_t handler) {
    if (!InSection(handler,512,".text")) return 0;
    // Validate FKeyEvent.Key, the comparison with the mapped Back FName,
    // and the repeat test together. The compiler changes register allocation.
    uintptr_t back = 0;
    for (unsigned i = 0; i + 37 <= 512; ++i) {
        const auto p = handler + i;
        if (*reinterpret_cast<const uint8_t*>(p) != 0x49 ||
            !ue::pattern_at(p, "49 8B 79 28 49 8B 41 18 48 8D 4F 08 48 85 FF 74 02 FF 01 "
                               "48 3B 05 ?? ?? ?? ?? 75 09 ?? ?? 01 45 38 ?? 0A 74 03")) continue;
        int32_t displacement;
        std::memcpy(&displacement, reinterpret_cast<const void*>(p + 22), 4);
        if (back) return 0;
        back = p + 26 + displacement;
    }
    return InSection(back,8,".data") ? back : 0;
}

// Recover the game's Back comparison independently of the current callback.
uintptr_t OptionsBack(uintptr_t handler) {
    if (InSection(handler,512,".text")) return BackKey(handler);
    if (!hooks::External(reinterpret_cast<void*>(handler))) return 0;
    // Match the Options state checks 78 bytes into the Steam 1.005 handler.
    const auto stock = ue::scan("45 33 FF 48 89 55 88 49 8B D9 49 8B F8 4C 8B E2 4C 8B F1 "
                                "4C 39 B9 88 04 00 00 74 10 48 8B CA E8 ?? ?? ?? ?? 49 8B C4 "
                                "E9 ?? ?? ?? ?? 44 38 B9 B9 05 00 00 74 5D 48 8B 89 C0 05 00 00", -78);
    return stock ? BackKey(stock.address) : 0;
}

KeyBinding CheckKeys(uintptr_t table, bool preparing) {
    const auto key = ue::resolve("game.ui.EquipWindow.KeyDown", true);
    const auto strictHandled = ue::resolve("ue.FReply.Handled");
    const auto handled = ue::resolve("ue.FReply.Handled",true);
    auto fail = [preparing](const char* reason) -> KeyBinding {
        Trace("MCM %s input unavailable: %s", preparing ? "prepare" : "bind", reason);
        return {};
    };
    if (!key || !handled) {
        Trace("MCM input symbols KeyDown=%s (%s) Handled=%s (%s)",
            ue::status_name(key.status),key.detail,ue::status_name(handled.status),handled.detail);
        return fail("native input symbols");
    }
    if (strictHandled && !ue::pattern_at(handled.address, "33 C0 C6 01 01 48 89 41 08 48 89 41 10 88 41 20"))
        return fail("FReply::Handled body");
    const auto rva = ue::rva_of(key.address);
    if (!rva) return fail("KeyDown outside game image");
    const auto image = key.address - rva;
    KeyLayout layout;
    {
        std::lock_guard<std::mutex> lock(layoutLock);
        if (verified.image == image) layout = verified;
    }
    const bool discover = layout.slot < 0;
    if (discover) {
        layout.image = image;
        layout.equipment = ue::class_sites("EndEquipWindow").vtable;
        layout.options = ue::class_sites("EndNewOptionsMenu").vtable;
    }
    constexpr int limit = 160;
    if (preparing) table = layout.options;
    if (!InSection(layout.equipment, limit * sizeof(void*), ".rdata") ||
        !InSection(layout.options, limit * sizeof(void*), ".rdata") ||
        !InSection(table, limit * sizeof(void*), ".rdata")) return fail("class or live vtable outside game rdata");

    // Equipment can replace its handler after the first successful check.
    // The live Options table must still agree with the named reference.
    if (discover) {
        for (int i = 0; i < limit; ++i) {
            if (reinterpret_cast<uintptr_t*>(layout.equipment)[i] != key.address) continue;
            if (layout.slot >= 0) return fail("ambiguous equipment KeyDown slot");
            layout.slot = i;
        }
        if (layout.slot < 0) {
            // The equipment vtable can already contain another mod's callback.
            // Identify the Options slot from its own unique, verified body.
            const auto event=ue::resolve("ue.UObject.ProcessEvent",true);
            if (!event) return fail("ProcessEvent anchor unavailable for Options input");
            // The same UE4.26 virtual-slot relationship used by RebirthUI.
            constexpr int keyAfterProcessEvent=49;
            for (int i=0;i+keyAfterProcessEvent<limit;++i) {
                if (reinterpret_cast<uintptr_t*>(layout.equipment)[i]!=event.address ||
                    reinterpret_cast<uintptr_t*>(layout.options)[i]!=event.address) continue;
                const int candidate=i+keyAfterProcessEvent;
                if (!OptionsBack(reinterpret_cast<uintptr_t*>(layout.options)[candidate])) continue;
                if (layout.slot>=0) return fail("ambiguous Options Back key slot");
                layout.slot=candidate;
            }
            if (layout.slot<0) return fail("equipment KeyDown replaced and no Options Back key slot found");
            Trace("MCM input recovered from verified Options handler");
        }
    }
    const int slot = layout.slot;
    const auto handler = reinterpret_cast<uintptr_t*>(table)[slot];
    if (handler != reinterpret_cast<uintptr_t*>(layout.options)[slot]) return fail("Options handler differs from reference");

    const bool external = !InSection(handler,512,".text");
    if (external && table != layout.options) return fail("foreign handler on unrelated table");
    const auto back = OptionsBack(handler);
    if (!back) return fail("Back key comparison missing, ambiguous, or outside game data");
    if (discover) {
        std::lock_guard<std::mutex> lock(layoutLock);
        verified = layout;
    }
    return {reinterpret_cast<void**>(table) + slot, reinterpret_cast<void*>(handler), back, handled.address, external};
}

uintptr_t Relative(uintptr_t next) {
    int32_t delta{};
    std::memcpy(&delta,reinterpret_cast<const void*>(next-4),4);
    return next+delta;
}

// Match the FKey call made by each registered EndSystemAPI wrapper.
// Its by-value parameter is a 24-byte copy with a shared details handle.
uintptr_t InputQuery(const ue::ClassSites& system,const char* name) {
    const auto method=ue::native(system,name);
    if (!method || !InSection(method.exec,0xd0,".text")) return 0;
    uintptr_t target{};
    for (auto p=method.exec;p<method.exec+0xc0;++p) {
        if (!ue::pattern_at(p,"48 8D 4D ?? E8 ?? ?? ?? ?? 48 8B 5D ?? 88 07 48 85 DB")) continue;
        if (target) return 0;
        target=Relative(p+9);
    }
    return InSection(target,32,".text") ? target : 0;
}

// The two predicates read the live key names. The setter selects opposite
// physical keys for them. Only inspect its references, never call it.
uintptr_t MenuReference(const ue::ClassSites& menu,const char* method,const char* pattern,
                        unsigned span,unsigned next) {
    const auto wrapper=ue::native(menu,method);
    if (!wrapper || !InSection(wrapper.exec,span,".text")) return 0;
    uintptr_t match{};
    // Both signatures fit in a 20-byte window inside their wrapper.
    for (auto p=wrapper.exec;p+20<=wrapper.exec+span;++p) {
        if (!ue::pattern_at(p,pattern)) continue;
        if (match) return 0;
        match=p;
    }
    return match ? Relative(match+next) : 0;
}

// Limit each search to one known part of the reflected keyboard row renderer.
// Require a unique match, including on builds with split hot and cold blocks.
uintptr_t KeyboardSite(uintptr_t start,unsigned bytes,uint8_t first,const char* pattern) {
    if (!InSection(start,bytes+64,".text")) return 0;
    uintptr_t result{};
    for (auto p=start;p<start+bytes;++p) {
        if (*reinterpret_cast<const uint8_t*>(p)!=first || !ue::pattern_at(p,pattern)) continue;
        if (result) return 0;
        result=p;
    }
    return result;
}

uintptr_t FreeTemporary(uintptr_t branch) {
    const auto block=Relative(branch+13);
    if (!InSection(block,10,".text") || !ue::pattern_at(block,"E8 ?? ?? ?? ?? E9") ||
        Relative(block+10)!=branch+13) return 0;
    return Relative(block+5);
}

uintptr_t KeyboardTable(uintptr_t setup,uintptr_t slot) {
    const auto getter=KeyboardSite(setup,950,0xE8,
        "E8 ?? ?? ?? ?? 41 8B CE 44 89 6C 24 34 41 8B FD 4C 89 6D A0 89 4D D8 "
        "48 8D 15 ?? ?? ?? ?? 48 8B 40 10 48 89 45 E8");
    if (!getter || !ue::pattern_at(slot-9,"42 0F B6 84 28")) return 0;
    const auto root=KeyboardSite(Relative(getter+5),64,0x48,"48 8D 05 ?? ?? ?? ?? 48 83 C4 28 C3");
    if (!root) return 0;
    const auto table=Relative(root+7)+16;
    uint32_t order{};
    std::memcpy(&order,reinterpret_cast<const void*>(slot-4),4);
    const auto columns=setup-ue::rva_of(setup)+order;
    if (!InSection(columns,3,".rdata") || std::memcmp(reinterpret_cast<void*>(columns),"\0\1\2",3)) return 0;
    return InSection(table,8,".data") ? table : 0;
}
}

KeyboardLayout FindKeyboardLayout() {
    uintptr_t exec{};
    if (!ue::live_find_function("EndMainOptionsMenu","OnOptionListKeyboardSetupItem",&exec)) return {};
    const auto call=KeyboardSite(exec,320,0x48,"48 01 7B 20 E8");
    if (!call) return {};
    const auto setup=Relative(call+9);
    const auto branch=KeyboardSite(setup,3400,0x80,"80 3E 03 0F 84");
    if (!branch) return {};
    // Steam 1.005 reads key and modifier planes with the same column stride.
    const auto slot=KeyboardSite(Relative(branch+9),82,0x48,
        "48 69 C8 F0 00 00 00 0F B6 44 24 31 4C 03 C1 48 8B 8B ?? ?? ?? ?? "
        "46 8A 8C 00 90 05 00 00 46 8A 84 00 D0 01 00 00 E8 ?? ?? ?? ?? 48 8B D0 48 8B CB E8");
    if (!slot || !InSection(slot-9,9,".text")) return {};
    KeyboardLayout layout;
    // Two independent FString cleanups must agree on the engine deallocator.
    const auto temp=KeyboardSite(setup,950,0x48,
        "48 8B 4D 08 48 85 C9 0F 85 ?? ?? ?? ?? 48 8D 4D 08 E8 ?? ?? ?? ?? "
        "48 8B D0 48 8D 4D 40 E8 ?? ?? ?? ?? 48 8B 4D 08 48 85 C9 0F 85");
    if (temp) {
        const auto release=FreeTemporary(temp);
        if (release && release==FreeTemporary(temp+34) && InSection(release,75,".text") &&
            ue::pattern_at(release,"48 85 C9 0F 84 ?? ?? ?? ?? 57 B8 50 00 00 00 E8") &&
            ue::pattern_at(release+55,"48 8B D7 48 8B 01 4C 8B 7C 24 30 48 83 C4 50 5F 48 FF 60 30"))
            layout.release=release;
    }
    const auto format=Relative(slot+43);
    if (layout.release && InSection(format,64,".text") &&
        ue::pattern_at(format,"48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 20 57 B8 20 00 00 00 E8 "
                              "?? ?? ?? ?? 48 2B E0 33 ED 41 0F B6 F0 48 89 2A 48 8B DA 48 89 6A 08 48 8B F9 45 84 C0"))
        layout.format=format;

    // Check the reflected map, 48-byte pairs, embedded row array, 104-byte
    // row stride, and byte-sized action lookup against the actual reader.
    const auto map=KeyboardSite(setup,950,0x48,"48 8D BB ?? ?? ?? ?? 48 8D 54 24 34 48 8B CF");
    const auto pairs=KeyboardSite(setup,950,0x48,"48 8D 0C 40 48 C1 E1 04 48 03 0F 0F 84 ?? ?? ?? ?? 45 33 ED 48 83 C1 08");
    const auto row=KeyboardSite(setup,950,0x3B,
        "3B 71 18 0F 8D ?? ?? ?? ?? 48 6B F6 68 48 03 71 10 48 89 75 E0 "
        "8A 46 01 8A C8 88 44 24 32 E8 ?? ?? ?? ?? 44 0F B6 F0");
    if (!map || !pairs || !row) return layout;
    int offset{};
    std::memcpy(&offset,reinterpret_cast<const void*>(map+3),4);
    const auto mapper=Relative(row+35);
    if (offset>0 && offset==ue::live_property_offset("EndMainOptionsMenu","_OptionItems") &&
        InSection(mapper,32,".text") && ue::pattern_at(mapper,"0F B6 D1 B8 8E 00 00 00 3B D0 0F 87")) {
        layout.options=offset;
        layout.mapper=mapper;
        layout.table=KeyboardTable(setup,slot);
    }
    return layout;
}

VirtualKeys FindVirtualKeys() {
    const auto menu=ue::class_sites("EndMenuAPI");
    if (!menu) return {};
    constexpr auto compare="48 8B 05 ?? ?? ?? ?? 48 39 01 48 8B 5C 24 ?? 0F 94 C0 88 07";
    const auto accept=MenuReference(menu,"Key_IsVirtualAccept",compare,0xc0,7);
    const auto back=MenuReference(menu,"Key_IsVirtualBack",compare,0xc0,7);
    const auto setter=MenuReference(menu,"SetVirtualAcceptRight",
        "0F 95 C1 48 39 5F 20 0F 95 C3 48 01 5F 20 E8 ?? ?? ?? ??",0x78,19);
    if (!accept || !back || !InSection(setter,0x63,".text")) return {};

    // Steam 1.005: test bRight, load Right and Bottom, and conditionally
    // assign both FKeys with the same copy operator. Resolve all RIP-relative
    // operands inside that validated instruction sequence.
    const auto p=setter+0x18;
    if (!ue::pattern_at(p,
        "84 C9 48 8D 35 ?? ?? ?? ?? 40 8A F9 48 8D 1D ?? ?? ?? ?? 48 8B D6 "
        "48 8D 0D ?? ?? ?? ?? 48 0F 44 D3 E8 ?? ?? ?? ?? 40 84 FF "
        "48 8D 0D ?? ?? ?? ?? 48 0F 44 DE 48 8B D3 48 8B 5C 24 30 "
        "48 8B 74 24 38 48 83 C4 20 5F E9 ?? ?? ?? ??")) return {};
    const auto copy=Relative(p+38);
    if (!InSection(copy,1,".text") || Relative(p+75)!=copy ||
        Relative(p+29)!=accept || Relative(p+48)!=back) return {};
    VirtualKeys keys{accept,back,Relative(p+19),Relative(p+9)};
    const uintptr_t addresses[]{keys.accept,keys.back,keys.bottom,keys.right};
    for (unsigned i=0;i<4;++i) {
        const auto key=addresses[i];
        if (key%8 || !InSection(key,24,".data")) return {};
        for (unsigned j=0;j<i;++j)
            if (key<addresses[j]+24 && addresses[j]<key+24) return {};
    }
    return keys;
}

// Resolve the FGenericApplicationMessageHandler table from Slate's
// constructor independently of its current callbacks. Verify the stock
// analog, press, and release functions and their shared user lookup too.
ControllerBinding FindController() {
    const auto table=ue::run_rule(
        "P48 8D 05 ?? ?? ?? ?? 41 83 C8 FF 48 89 86 18 01 00 00 4C 89 A6 20 01 00 00|@3|Tr");
    constexpr unsigned analogSlot=17; // FGenericApplicationMessageHandler::OnControllerAnalog
    if (!table || !InSection(table.address,(analogSlot+6)*sizeof(void*),".rdata")) return {};
    auto slots=reinterpret_cast<void**>(table.address)+analogSlot;
    if (slots[3]!=slots[5] || !InSection(uintptr_t(slots[3]),1,".text") ||
        !InSection(uintptr_t(slots[4]),1,".text")) return {};
    const char* patterns[]{
        "48 89 5C 24 10 55 56 57 48 8D 6C 24 B9 B8 B0 00 00 00 E8 ?? ?? ?? ?? "
        "48 2B E0 C5 F8 29 B4 24 A0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 "
        "48 89 45 27 48 8B F1 4C 8D 4D 07 48 8B 89 ?? ?? ?? ?? 48 8B DA C5 F9 EF C0 "
        "C5 F8 28 F3 48 8B 01 48 89 55 07 48 8D 55 1F C5 FA 7F 45 0F FF 50 10",
        "48 89 55 17 45 8A F1 48 8B DA C5 F9 EF C0 48 8B CE "
        "4C 8D 4D 17 48 8D 55 2F C5 FA 7F 45 1F E8 ?? ?? ?? ?? 80 7D 33 00",
        "48 89 55 CF 45 8A F9 48 8B DA C5 F9 EF C0 49 8B CE "
        "4C 8D 4D CF 48 8D 55 1F C5 FA 7F 45 D7 E8 ?? ?? ?? ?? 33 F6 40 38 75 23"
    };
    ue::Result matches[3]{};
    ue::scan_batch(patterns,matches,3);
    if (!matches[0] || !matches[1] || !matches[2]) return {};
    const auto press=matches[1].address-53, release=matches[2].address-51;
    if (!InSection(press,128,".text") || !InSection(release,128,".text") ||
        !ue::pattern_at(press,"48 89 5C 24 10 48 89 74 24 20 55 57 41 56 48 8D 6C 24 B9") ||
        !ue::pattern_at(release,"48 89 5C 24 10 55 56 57 41 56 41 57 48 8D 6C 24 C9") ||
        Relative(press+88)!=Relative(release+86) || !InSection(Relative(press+88),1,".text")) return {};

    ControllerBinding result{slots,slots[0],slots[1],slots[2]};
    if (!result) return {};
    if (uintptr_t(result.analog)==matches[0].address && uintptr_t(result.press)==press &&
        uintptr_t(result.release)==release) return result;

    // Accept a complete, distinct set from a single loaded DLL. Refuse
    // partial replacements, mixed owners, and mismatched game functions.
    if (result.analog==result.press || result.analog==result.release || result.press==result.release)
        return {};
    void* owner{};
    void* handlers[]{result.analog,result.press,result.release};
    for (auto handler:handlers) {
        MEMORY_BASIC_INFORMATION page{};
        if (!VirtualQuery(handler,&page,sizeof page) || (owner && page.AllocationBase!=owner) ||
            !hooks::External(handler)) return {};
        owner=page.AllocationBase;
    }
    result.external=true;
    return result;
}

PauseBinding FindPauseAction() {
    // The first predicate is Rebirth's mapped PauseMenu request. A separate
    // secondary request and the later pause/main-menu choice stay stock.
    const auto hit=ue::scan("E8 ?? ?? ?? ?? 84 C0 75 0C E8 ?? ?? ?? ?? 41 8A FC 84 C0 74 03 "
                            "40 B7 01 48 8D 15 ?? ?? ?? ?? 48 8D 4D ?? E8 ?? ?? ?? ??");
    if (!hit || !InSection(hit.address,0x110,".text")) return {};
    const auto site=hit.address;
    const auto action=Relative(site+5);
    if (!InSection(action,0x140,".text") ||
        !ue::pattern_at(action,"B8 48 00 00 00 E8 ?? ?? ?? ?? 48 2B E0 48 8B 05 ?? ?? ?? ?? 48 8B 88 F0 02 00 00 83 79 08 00")) return {};
    const auto system=ue::class_sites("EndSystemAPI");
    if (!system) return {};
    const auto pressed=InputQuery(system,"IsInputKeyPressed");
    const auto down=InputQuery(system,"IsInputKeyDown");
    if (!pressed || !down || pressed==down) return {};
    // Both branches copy the same FKey. The ordinary branch must call
    // the registered pressed query, and the sibling map gate checks down.
    uintptr_t load{};
    for (auto p=action;p+54<=action+0x140;++p) {
        if (*reinterpret_cast<const uint8_t*>(p)!=0x48 || !ue::pattern_at(p,"48 8B 05 ?? ?? ?? ?? 48 89 44 24 20 48 8B 05 ?? ?? ?? ?? 48 89 44 24 28 "
        "48 8B 05 ?? ?? ?? ?? 48 89 44 24 30 48 85 C0 74 03 FF 40 08 48 8D 4C 24 20 E8 ?? ?? ?? ??") ||
            Relative(p+54)!=pressed) continue;
        if (load) return {};
        load=p;
    }
    if (!load) return {};
    const auto key=Relative(load+7);
    const auto gate=site+0xe0;
    if (!InSection(key,24,".data") || Relative(load+19)!=key+8 || Relative(load+31)!=key+16 ||
        !ue::pattern_at(gate,"48 8D 15 ?? ?? ?? ?? 48 8D 4D ?? E8 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? 84 C0 0F 85") ||
        Relative(gate+7)!=key || Relative(gate+24)!=down) return {};
    return {site,action,key,down};
}

bool PrepareKeys() {
    return bool(CheckKeys(0, true));
}

KeyBinding FindKeys(uintptr_t table) {
    return table ? CheckKeys(table, false) : KeyBinding{};
}
}
