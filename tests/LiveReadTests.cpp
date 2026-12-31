// Compile the adapter here so these synthetic object slots and region checks
// need no test hooks in the DLL or changes to the public SDK.
#include "../third_party/rebirth_addr/rebirth_addr.cpp"
#include <cassert>
#include <cstdio>
#include <thread>

int main() {
    using namespace rebirth_addr;
    unsigned char array[kArrNum + sizeof(int32_t)]{};
    unsigned char object[kObjIndex + sizeof(int32_t)]{};
    uintptr_t item[3]{reinterpret_cast<uintptr_t>(object)};
    uintptr_t chunk = reinterpret_cast<uintptr_t>(item);
    uintptr_t chunks = reinterpret_cast<uintptr_t>(&chunk);
    int32_t count = 1;
    std::memcpy(array + kArrObjects, &chunks, sizeof chunks);
    std::memcpy(array + kArrNum, &count, sizeof count);
    g_live_base = mod().base;
    g_live_ready = true;
    g_array = reinterpret_cast<uintptr_t>(array);
    const auto widget = item[0];
    assert(live_object_valid(widget) && seen.empty());
    {
        LiveReadBatch outer;
        assert(live_object_valid(widget) && !seen.empty());
        {
            LiveReadBatch nested;
            item[1] = 1u << 29;
            assert(!live_object_valid(widget));
            item[1] = 0;
            item[0] = 0;
            assert(!live_object_valid(widget));
            item[0] = widget;
        }
        assert(!seen.empty() && live_object_valid(widget));
        std::thread other([&] {
            assert(read_depth == 0 && seen.empty());
            assert(live_object_valid(widget) && seen.empty());
        });
        other.join();
        assert(!seen.empty());
    }
    assert(seen.empty() && read_depth == 0);

    // Names must be copied live too, including the UTF-16 path.
    unsigned char pool[kPoolBlocks + sizeof(uintptr_t)]{};
    unsigned char block[64]{};
    const auto blockAddress = reinterpret_cast<uintptr_t>(block);
    std::memcpy(pool + kPoolBlocks, &blockAddress, sizeof blockAddress);
    g_pool = reinterpret_cast<uintptr_t>(pool);
    {
        LiveReadBatch names;
        char buf[16]{};
        uint16_t header = 2u << 6;
        std::memcpy(block + kNameHeader, &header, sizeof header);
        auto text = block + kNameHeader + sizeof header;
        std::memcpy(text, "AB", 2);
        assert(live_name(0, buf, sizeof buf) && std::strcmp(buf,"AB") == 0);
        assert(!name_eq({0,0}, "ab", 2)); // Class and function names stay exact.
        assert(name_eq({0,0}, "aB", 2, true));
        assert(name_eq({0,69}, "ab_68", 5, true));
        assert(!name_eq({0,69}, "ab_69", 5, true));
        assert(!name_eq({0,0}, "a", 1, true));
        header |= 1;
        std::memcpy(block + kNameHeader, &header, sizeof header);
        std::memcpy(text, L"CD", 2 * sizeof(wchar_t));
        assert(live_name(0, buf, sizeof buf) && std::strcmp(buf,"CD") == 0);
        assert(!live_name(0, buf, 2));
    }

    // A HUD sweep must resume at the next unread slot, even if a tick
    // starts past its deadline or a match fills the output buffer.
    {
        FieldReadBatch batch;
        constexpr int size = 36;
        uintptr_t slots[size][3]{};
        static_assert(sizeof(slots[0]) == kItemSize);
        unsigned char instance[kObjName + sizeof(Name)]{};
        unsigned char cls[kObjName + sizeof(Name)]{};
        const auto type = reinterpret_cast<uintptr_t>(cls);
        std::memcpy(instance+kObjClass, &type, sizeof type);
        int index = 20;
        std::memcpy(instance+kObjIndex, &index, sizeof index);
        slots[index][0] = reinterpret_cast<uintptr_t>(instance);
        chunk = reinterpret_cast<uintptr_t>(slots);
        std::memcpy(array+kArrNum, &size, sizeof size);
        const char* classes[]{"CD"};
        int cursor{};
        uintptr_t found{};
        const auto expired = std::chrono::steady_clock::time_point::min();
        assert(!live_instances(classes,1,cursor,size,&found,1,expired));
        assert(cursor > 0 && cursor <= index);
        assert(live_instances(classes,1,cursor,size,&found,1,expired)==1);
        assert(cursor==index+1 && found==slots[index][0]);
        assert(!live_instances(classes,1,cursor,size,&found,1,expired) && cursor==size);
        slots[index][0]=0;
        assert(!live_object_valid(found));
        chunk = reinterpret_cast<uintptr_t>(item);
        std::memcpy(array+kArrNum, &count, sizeof count);
    }

    // A callback can revoke a previously readable mapping mid-draw.
    auto page = VirtualAlloc(nullptr,4096,MEM_COMMIT | MEM_RESERVE,PAGE_READWRITE);
    assert(page);
    const auto address = reinterpret_cast<uintptr_t>(page);
    {
        LiveReadBatch row;
        int value = -1;
        assert(rd(address,value) && value == 0);
        DWORD previous{};
        assert(VirtualProtect(page,4096,PAGE_NOACCESS,&previous));
        assert(!rd(address,value) && seen.empty());
        assert(!rd(address,value));
        assert(VirtualProtect(page,4096,previous,&previous));
        assert(rd(address,value) && value == 0);
    }
    {
        FieldReadBatch scan;
        int value{};
        *static_cast<int*>(page)=42;
        assert(rd(address,value) && value==42);
        assert(!resident_readable(address+4095,2));
        DWORD previous{};
        assert(VirtualProtect(page,4096,PAGE_NOACCESS,&previous));
        assert(!rd(address,value));
        assert(VirtualProtect(page,4096,previous,&previous));
        assert(rd(address,value) && value==42);
    }
    assert(!field_depth && !read_depth);
    assert(VirtualFree(page,0,MEM_RELEASE));
    assert(seen.empty());
    std::puts("Scoped UI reads, slot reuse, pending deletion, and invalidation passed");
}
