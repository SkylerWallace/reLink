// Map only file-backed bytes at the preferred image base. Never execute game code.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <stdexcept>
#include "rebirth_addr.h"
#include "Settings.h"
#include "MenuDiscovery.h"
#include "Dispatcher.h"
#include "MenuKeys.h"
#include "ArchiveBindings.h"

namespace settings {
void Trace(const char* format, ...) {
    va_list args;
    va_start(args,format);
    std::vprintf(format,args);
    va_end(args);
    std::puts("");
}
}
namespace {
struct Image {
    HANDLE file = INVALID_HANDLE_VALUE;
    unsigned char* base = nullptr;

    ~Image() {
        if (base) VirtualFree(base, 0, MEM_RELEASE);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }

    void read(void* buffer, DWORD size) const {
        DWORD got = 0;
        if (!ReadFile(file, buffer, size, &got, nullptr) || got != size)
            throw std::runtime_error("file read failed");
    }

    void seek(DWORD position) const {
        if (SetFilePointer(file, static_cast<LONG>(position), nullptr, FILE_BEGIN) == INVALID_SET_FILE_POINTER)
            throw std::runtime_error("invalid position");
    }

    void open(const wchar_t* path) {
        file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) throw std::runtime_error("cannot open executable");
        IMAGE_DOS_HEADER dos{};
        read(&dos, sizeof dos);
        if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0)
            throw std::runtime_error("bad DOS header");
        seek(dos.e_lfanew);
        IMAGE_NT_HEADERS64 nt{};
        read(&nt, sizeof nt);
        const auto& opt = nt.OptionalHeader;
        const auto sectionEnd = static_cast<size_t>(dos.e_lfanew) + sizeof nt +
                                nt.FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER);
        if (nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
            nt.FileHeader.SizeOfOptionalHeader != sizeof opt || opt.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
            sectionEnd > opt.SizeOfHeaders || opt.SizeOfHeaders > opt.SizeOfImage ||
            !opt.ImageBase || opt.SizeOfImage > 512 * 1024 * 1024)
            throw std::runtime_error("expected a local x64 Rebirth executable");
        base = static_cast<unsigned char*>(VirtualAlloc(reinterpret_cast<void*>(opt.ImageBase),
            opt.SizeOfImage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!base) throw std::runtime_error("preferred base unavailable");
        seek(0);
        read(base, opt.SizeOfHeaders);
        auto section = reinterpret_cast<IMAGE_SECTION_HEADER*>(base + dos.e_lfanew + sizeof nt);
        for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i, ++section) {
            const auto rva = section->VirtualAddress;
            if (rva < opt.SizeOfHeaders || rva > opt.SizeOfImage ||
                section->Misc.VirtualSize > opt.SizeOfImage - rva ||
                section->SizeOfRawData > opt.SizeOfImage - rva)
                throw std::runtime_error("invalid section");
            seek(section->PointerToRawData);
            read(base + rva, section->SizeOfRawData);
        }
    }
};
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 2 && argc != 3) return 2;
    try {
        Image image;
        image.open(argv[1]);
        rebirth_addr::bind_module(reinterpret_cast<uintptr_t>(image.base));
        const auto controller=settings::mcm::FindController();
        if (!controller) throw std::runtime_error("Missing native controller dispatch");
        controller.slots[2]=controller.press;
        if (settings::mcm::FindController()) throw std::runtime_error("Accepted altered controller table");
        controller.slots[2]=controller.release;
        if (settings::mcm::FindController().slots!=controller.slots)
            throw std::runtime_error("Controller table did not recover");
        std::puts("Native controller analog, press, and release dispatch verified");
        const auto pause=settings::mcm::FindPauseAction();
        std::printf("Native field pause action: %s\n",pause ? "verified" : "unavailable");
        if (pause) {
            auto* opcode=reinterpret_cast<unsigned char*>(pause.site);
            *opcode=0x90;
            if (settings::mcm::FindPauseAction()) throw std::runtime_error("Modified pause call accepted");
            *opcode=0xe8;
        }
        const auto routes = settings::archives::ResolveRoutes();
        std::printf("Archive bindings plugin=%s loader=%s loose=%s\n", routes.plugin.detail,
                    routes.loader.detail, routes.loose.detail);
        if (!routes) std::puts("Archive interception unavailable, keep native loading");
        settings::Sites sites{};
        settings::Sites batched{};
        settings::MenuDiscovery pass;
        pass.Prepare();
        for (const auto& group : settings::groups) {
            const auto error = settings::Discover(group, sites);
            const auto batchError = pass.Discover(group, batched);
            if (!!error != !!batchError || (error && std::strcmp(error, batchError)))
                throw std::runtime_error("batched discovery status changed");
            for (size_t i = group.begin; i < group.end; ++i) {
                if (sites[i].registration != batched[i].registration ||
                    sites[i].original != batched[i].original ||
                    sites[i].functionCache != batched[i].functionCache)
                    throw std::runtime_error("batched menu binding changed");
            }
            std::printf("%s: %s\n", group.owner, error ? error : "verified");
            if (error && !group.begin) return 1;
        }
        const char* mixed[] = {nullptr, "EndStartMenu", "MissingMenuForTest", "bad|name", "EndStartMenu"};
        rebirth_addr::ClassSites results[std::size(mixed)]{};
        rebirth_addr::class_sites_batch(mixed, std::size(mixed), results);
        if (results[0].status != rebirth_addr::Status::BadPattern || !results[1] ||
            results[2] || results[3].status != rebirth_addr::Status::BadPattern ||
            results[1].class_global != results[4].class_global)
            throw std::runtime_error("one class affected another batch result");
        for (auto name : {"ue.FNamePool", "ue.GUObjectArray"}) {
            if (!rebirth_addr::resolve(name)) throw std::runtime_error(name);
            std::printf("%s verified\n", name);
        }
        const auto table = rebirth_addr::class_sites("EndNewOptionsMenu").vtable;
        const auto equipment = rebirth_addr::class_sites("EndEquipWindow").vtable;
        const auto key = rebirth_addr::resolve("game.ui.EquipWindow.KeyDown");
        if (!equipment || !key) throw std::runtime_error("Equipment KeyDown missing");
        auto* entries = reinterpret_cast<uintptr_t*>(equipment);
        int keySlot=-1;
        for (int i=0;i<160;++i) if (entries[i]==key.address) {
            if (keySlot>=0) throw std::runtime_error("Equipment KeyDown ambiguous");
            keySlot=i;
        }
        if (keySlot<0) throw std::runtime_error("Equipment KeyDown slot missing");
        // Optionally map the released LocalSplitScreen DLL without running
        // its entry point. Simulate both replacements before discovery.
        uintptr_t coop{}, stockBack{};
        auto& option = reinterpret_cast<uintptr_t*>(table)[keySlot];
        const auto original = option;
        if (argc == 3) {
            const auto module = LoadLibraryExW(argv[2], nullptr, DONT_RESOLVE_DLL_REFERENCES);
            if (!module) throw std::runtime_error("Cannot map DLL fixture");
            const auto base = reinterpret_cast<uintptr_t>(module);
            const auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
            const auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
            coop = base + nt->OptionalHeader.AddressOfEntryPoint;
            option = coop;
        }
        entries[keySlot]=0; // Simulate a vtable hook installed before reLink.
        if (!settings::mcm::PrepareKeys()) throw std::runtime_error("Could not recover Options from earlier equipment hook");
        if (coop) {
            // Stand-ins from an already loaded DLL, never executed.
            controller.slots[0]=reinterpret_cast<void*>(coop);
            if (settings::mcm::FindController()) throw std::runtime_error("Partial controller chain accepted");
            controller.slots[1]=reinterpret_cast<void*>(coop+1);
            controller.slots[2]=reinterpret_cast<void*>(coop+2);
            const auto previous=settings::mcm::FindController();
            if (!previous || !previous.external || previous.analog!=controller.slots[0] ||
                previous.press!=controller.slots[1] || previous.release!=controller.slots[2])
                throw std::runtime_error("Existing controller callbacks lost");
            controller.slots[0]=controller.analog;
            controller.slots[1]=controller.press;
            controller.slots[2]=controller.release;
            std::puts("External native controller dispatch preserved");
            const auto chained = settings::mcm::FindKeys(table);
            if (!chained || !chained.external || chained.original != reinterpret_cast<void*>(coop))
                throw std::runtime_error("External DLL callback lost");
            stockBack = chained.back;
            option = original;
        }
        entries[keySlot]=key.address;

        if (!settings::mcm::PrepareKeys()) throw std::runtime_error("Options key preparation");
        if (settings::mcm::FindKeys(0)) throw std::runtime_error("Missing Options table accepted");
        const auto keys = settings::mcm::FindKeys(table);
        if (!keys || keys.external) throw std::runtime_error("Options key routing");
        const auto mapped=settings::mcm::FindVirtualKeys();
        if (!mapped || mapped.back!=keys.back) throw std::runtime_error("Virtual keys disagree with Options");
        // Both predicates must agree with the setter. Redirect just the
        // Accept comparison to Back in this nonexecuting inspection copy.
        const auto menu=rebirth_addr::class_sites("EndMenuAPI");
        const auto accept=rebirth_addr::native(menu,"Key_IsVirtualAccept");
        if (!accept) throw std::runtime_error("Missing virtual Accept predicate");
        auto* operand=reinterpret_cast<unsigned char*>(accept.exec);
        unsigned changed=0;
        for (unsigned i=0;i+10<=0xc0;++i) {
            const auto p=accept.exec+i;
            if (!rebirth_addr::pattern_at(p,"48 8B 05 ?? ?? ?? ?? 48 39 01")) continue;
            int32_t old{};
            std::memcpy(&old,operand+i+3,4);
            if (p+7+old!=mapped.accept) continue;
            const auto alternate=static_cast<int32_t>(mapped.back-(p+7));
            std::memcpy(operand+i+3,&alternate,4);
            if (settings::mcm::FindVirtualKeys()) throw std::runtime_error("Altered virtual Accept accepted");
            std::memcpy(operand+i+3,&old,4);
            ++changed;
        }
        if (changed!=1 || settings::mcm::FindVirtualKeys().accept!=mapped.accept)
            throw std::runtime_error("Virtual key recovery");
        std::puts("Virtual Confirm and Back verified against the game setter and Options");

        if (coop) {
            if (keys.back != stockBack) throw std::runtime_error("External DLL Back mismatch");
            option = reinterpret_cast<uintptr_t>(&wmain);
            if (settings::mcm::FindKeys(table)) throw std::runtime_error("Inspector callback accepted");
            option = original;
            std::puts("External DLL callback and stock Back binding verified");
        }
        // Simulate equipment registration on this private, nonexecuting
        // image. The Options handler must still be independently validated.
        const auto equip = rebirth_addr::class_sites("EndEquipWindow").vtable;
        auto offset = reinterpret_cast<uintptr_t>(keys.slot) - table;
        auto sibling = reinterpret_cast<void**>(equip + offset);
        *sibling = nullptr;
        if (!settings::mcm::FindKeys(table)) throw std::runtime_error("Equipment displaced Options");
        if (!settings::mcm::PrepareKeys()) throw std::runtime_error("Repeated preparation failed");
        if (settings::mcm::FindKeys(equip)) throw std::runtime_error("Mismatched table accepted");
        *keys.slot = nullptr;
        if (settings::mcm::FindKeys(table)) throw std::runtime_error("Unverified Options handler accepted");
        if (settings::mcm::PrepareKeys()) throw std::runtime_error("Stale preparation accepted");
        *keys.slot = keys.original;
        if (!settings::mcm::FindKeys(table)) throw std::runtime_error("Options did not recover");
        std::puts("Options key routing verified before and after equipment registration");
        // The image is private, writable data. Simulate an earlier mod's
        // jump before a fresh resolution, without executing any image bytes.
        if (routes) {
            // Another loader can replace the six-byte plugin call
            // during attach. Never overwrite its owner or assume a late mount.
            auto* plugin = reinterpret_cast<unsigned char*>(routes.plugin.address);
            const auto first = plugin[0], last = plugin[5];
            plugin[0] = 0xe8;
            plugin[5] = 0x90;
            if (settings::archives::ResolveRoutes())
                throw std::runtime_error("Occupied plugin mount accepted");
            plugin[0] = first;
            plugin[5] = last;
            if (!settings::archives::ResolveRoutes())
                throw std::runtime_error("Restored plugin mount unavailable");
            std::puts("Plugin mount conflict and recovery verified");
            auto* loader = reinterpret_cast<unsigned char*>(routes.loader.address);
            unsigned char saved[5];
            std::memcpy(saved,loader,sizeof saved);
            const unsigned char jump[] = {0xe9,0,0,0,0};
            std::memcpy(loader,jump,sizeof jump);
            auto hooked = settings::archives::ResolveRoutes();
            if (!hooked || hooked.loader.address!=routes.loader.address ||
                hooked.loose.address!=routes.loose.address)
                throw std::runtime_error("Existing archive loader hook not resolved");
            std::memcpy(loader,saved,sizeof saved);
        }
        const auto event = rebirth_addr::resolve("ue.UObject.ProcessEvent");
        if (!event) throw std::runtime_error("Missing stock ProcessEvent");
        auto* entry = reinterpret_cast<unsigned char*>(event.address);
        const unsigned char jump[] = {0xe9,0,0,0,0};
        std::memcpy(entry,jump,sizeof jump);
        rebirth_addr::bind_module(reinterpret_cast<uintptr_t>(image.base));
        const auto strict = rebirth_addr::resolve("ue.UObject.ProcessEvent");
        const auto callable = settings::ui::ResolveDispatcher();
        if (strict.status!=rebirth_addr::Status::CheckFailed || !callable ||
            callable.address!=event.address || std::memcmp(entry,jump,sizeof jump))
            throw std::runtime_error("Existing ProcessEvent hook not preserved");
        std::puts("ProcessEvent call accepted an existing hook, strict lookup refused it");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
