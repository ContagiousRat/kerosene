#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <Psapi.h>
#include <winternl.h>
#include "Core/WebAuth/skStr.h"

#include "Driver/Driver.h"
#include "Core/RobloxClient.h"
#include "Globals.hxx"
#include "PurchaseNotifier.h"

#pragma comment(lib, "Psapi.lib")
#pragma comment(lib, "ntdll.lib")

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace purchase_notifier {

void replay_product(uintptr_t context, uint64_t userId, uint64_t productId, bool purchased);

namespace {
    constexpr uintptr_t kBoundFnOffset = 0x78;
    constexpr size_t kAllocationSize = 0x800;
    constexpr uintptr_t kStateOffset = 0x0;
    constexpr uintptr_t kThunkOffsetBase = 0x100;
    constexpr uintptr_t kThunkStride = 0x80;
    constexpr uintptr_t kCaveMinOffset = 0x2000;
    constexpr std::chrono::milliseconds kPollInterval(50);
    constexpr std::chrono::milliseconds kDuplicateWindow(500);

    enum class EventId : uint64_t {
        Bundle = 1,
        GamePass,
        Premium,
        Product,
        Purchase,
        Subscription,
        RobloxSubscription,
        Bulk,
    };

    struct RemotePurchaseState {
        uint64_t sequence = 0;
        uint64_t eventId = 0;
        uint64_t arg0 = 0;
        uint64_t arg1 = 0;
        uint64_t arg2 = 0;
        uint64_t arg3 = 0;
    };

    struct DescriptorHook {
        const char* name = nullptr;
        uintptr_t descriptorRva = 0;
        EventId eventId = EventId::Product;
        uintptr_t thunk = 0;
        bool installed = false;
    };

    std::array<DescriptorHook, 8> g_hooks = {{
        { XS("SignalPromptBundlePurchaseFinidshed").c_str(), 0x751CD70, EventId::Bundle },
        { XS("SignalPromptGamePassPurchaseFinished").c_str(), 0x751CE10, EventId::GamePass },
        { XS("SignalPromptPremiumPurchaseFinished").c_str(), 0x751CEB0, EventId::Premium },
        { XS("SignalPromptProductPurchaseFinished").c_str(), 0x751CF40, EventId::Product },
        { XS("SignalPromptPurchaseFinished").c_str(), 0x751CFE0, EventId::Purchase },
        { XS("SignalPromptSubscriptionPurchaseFinished").c_str(), 0x751D080, EventId::Subscription },
        { XS("SignalPromptRobloxSubscriptionPurchaseFinished").c_str(), 0x751D130, EventId::RobloxSubscription },
        { XS("SignalPromptBulkPurchaseFinished").c_str(), 0x751D1E0, EventId::Bulk },
    }};

    uintptr_t g_codeCaveBase = 0;
    uintptr_t g_remoteState = 0;
    uint64_t g_lastPrintedSequence = 0;
    RemotePurchaseState g_lastDeliveredEvent{};
    std::chrono::steady_clock::time_point g_lastDeliveredAt{};
    bool g_reportedReady = false;
    std::vector<CapturedPurchase> g_capturedPurchases;
    std::mutex g_purchaseMutex;
    std::vector<std::string> g_toasts;
    std::mutex g_toastMutex;
    uintptr_t g_originalFns[8] = {};
    bool g_allHooksInstalled = false;
    int g_installFailStreak = 0;

    void push_toast(std::string msg)
    {
        std::lock_guard<std::mutex> lock(g_toastMutex);
        if (g_toasts.size() > 12)
            g_toasts.erase(g_toasts.begin());
        g_toasts.push_back(std::move(msg));
    }

    bool driver_ready() {
        return Driver && Driver->Get_Handle() != nullptr;
    }

    bool is_valid_remote(uintptr_t address) {
        return address >= 0x10000 && address < 0x7FFFFFFFFFFF;
    }

    bool read_remote(uintptr_t address, void* data, size_t size) {
        if (!is_valid_remote(address) || !data || !size || !driver_ready())
            return false;

        return Driver->ReadRaw(address, data, size) == size;
    }

    bool write_remote(uintptr_t address, const void* data, size_t size) {
        if (!is_valid_remote(address) || !data || !size || !driver_ready())
            return false;

        return Driver->WriteRaw(address, data, size) == size;
    }

    size_t remote_page_size() {
        static size_t pageSize = [] {
            SYSTEM_INFO info{};
            GetSystemInfo(&info);
            return static_cast<size_t>(info.dwPageSize ? info.dwPageSize : 0x1000);
        }();

        return pageSize;
    }

    uintptr_t allocate_remote_page(DWORD protection) {
        if (!driver_ready())
            return 0;

        return static_cast<uintptr_t>(Driver->Alloc(remote_page_size(), protection));
    }

    struct CaveScanModule {
        std::string name;
        uintptr_t base = 0;
        uintptr_t minOffset = 0x1000;
    };

    const std::array<std::string, 8>& image_code_cave_modules() {
        static const std::array<std::string, 8> modules = {
            XS("winsta.dll").c_str(),
            XS("win32u.dll").c_str(),
            XS("uxtheme.dll").c_str(),
            XS("dwmapi.dll").c_str(),
            XS("msctf.dll").c_str(),
            XS("TextInputFramework.dll").c_str(),
            XS("CoreMessaging.dll").c_str(),
            XS("user32.dll").c_str()
        };
        return modules;
    }

    std::string lowercase_ascii(std::string value) {
        for (char& c : value) {
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c - 'A' + 'a');
        }
        return value;
    }

    std::vector<CaveScanModule> build_cave_scan_modules() {
        std::vector<CaveScanModule> out;
        std::unordered_map<std::string, bool> seen;

        auto add_module = [&](const std::string& name, uintptr_t base, uintptr_t minOffset) {
            if (!base || name.empty())
                return;

            const std::string key = lowercase_ascii(name);
            if (key == XS("ntdll.dll").c_str())
                return;

            if (seen.find(key) != seen.end())
                return;

            seen.emplace(key, true);
            CaveScanModule module{};
            module.name = name;
            module.base = base;
            module.minOffset = minOffset;
            out.push_back(std::move(module));
        };

        if (!driver_ready())
            return out;

        for (const auto& moduleName : image_code_cave_modules()) {
            const uintptr_t base = static_cast<uintptr_t>(Driver->GetModuleBase(moduleName));
            const uintptr_t minOffset = moduleName == XS("winsta.dll").c_str()
                ? kCaveMinOffset
                : 0x1000;
            add_module(moduleName, base, minOffset);
        }

        HANDLE process = Driver->Get_Handle();

        HMODULE modules[1024]{};
        DWORD needed = 0;
        if (!EnumProcessModules(process, modules, sizeof(modules), &needed))
            return out;

        const size_t count = std::min<size_t>(needed / sizeof(HMODULE), std::size(modules));
        for (size_t index = 0; index < count; ++index) {
            char moduleName[MAX_PATH]{};
            if (!GetModuleBaseNameA(process, modules[index], moduleName, static_cast<DWORD>(sizeof(moduleName))))
                continue;

            add_module(moduleName, reinterpret_cast<uintptr_t>(modules[index]), 0x1000);
        }

        return out;
    }

    uintptr_t find_code_cave_in_module(uintptr_t moduleBase, size_t neededBytes, uintptr_t minModuleOffset) {
        if (!is_valid_remote(moduleBase) || !neededBytes)
            return 0;

        IMAGE_DOS_HEADER dos{};
        if (!read_remote(moduleBase, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE)
            return 0;

        IMAGE_NT_HEADERS64 nt{};
        const uintptr_t ntAddress = moduleBase + static_cast<uintptr_t>(dos.e_lfanew);
        if (!read_remote(ntAddress, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE)
            return 0;

        const uintptr_t sectionBase = ntAddress + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
        std::vector<uint8_t> buffer;

        for (WORD sectionIndex = 0; sectionIndex < nt.FileHeader.NumberOfSections; ++sectionIndex) {
            IMAGE_SECTION_HEADER section{};
            if (!read_remote(sectionBase + static_cast<uintptr_t>(sectionIndex) * sizeof(section), &section, sizeof(section)))
                break;

            if ((section.Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0)
                continue;

            const uintptr_t sectionOffset = section.VirtualAddress;
            const size_t sectionSize = section.Misc.VirtualSize ? section.Misc.VirtualSize : section.SizeOfRawData;
            if (!sectionOffset || sectionSize < neededBytes)
                continue;

            uintptr_t scanStartOffset = sectionOffset;
            if (scanStartOffset < minModuleOffset)
                scanStartOffset = minModuleOffset;
            if (scanStartOffset >= sectionOffset + sectionSize)
                continue;

            const uintptr_t scanStart = moduleBase + scanStartOffset;
            const size_t scanSize = static_cast<size_t>(sectionOffset + sectionSize - scanStartOffset);
            buffer.assign(scanSize, 0);
            if (!read_remote(scanStart, buffer.data(), buffer.size()))
                continue;

            size_t runStart = 0;
            size_t runLength = 0;
            for (size_t byteIndex = 0; byteIndex < buffer.size(); ++byteIndex) {
                const uint8_t byte = buffer[byteIndex];
                const bool caveByte = byte == 0x00 || byte == 0xCC || byte == 0x90;
                if (!caveByte) {
                    runLength = 0;
                    runStart = byteIndex + 1;
                    continue;
                }

                ++runLength;
                if (runLength < neededBytes)
                    continue;

                uintptr_t candidate = scanStart + runStart;
                const uintptr_t alignedCandidate = (candidate + 0x0F) & ~static_cast<uintptr_t>(0x0F);
                const size_t alignmentLoss = static_cast<size_t>(alignedCandidate - candidate);
                if (runLength >= neededBytes + alignmentLoss)
                    return alignedCandidate;
            }
        }

        return 0;
    }

    uintptr_t find_image_code_cave(size_t neededBytes) {
        const auto modules = build_cave_scan_modules();
        for (const auto& module : modules) {
            const uintptr_t cave = find_code_cave_in_module(module.base, neededBytes, module.minOffset);
            if (cave)
                return cave;
        }

        return 0;
    }

    bool protect_remote_pages(uintptr_t address, size_t size, DWORD protection, DWORD* oldProtect, uintptr_t* protectedBase, size_t* protectedSize) {
        if (!is_valid_remote(address) || !size || !driver_ready())
            return false;

        HANDLE process = Driver->Get_Handle();
        const size_t pageSize = remote_page_size();
        const uintptr_t pageMask = ~(static_cast<uintptr_t>(pageSize) - 1);
        const uintptr_t base = address & pageMask;
        const uintptr_t end = (address + size + pageSize - 1) & pageMask;
        const size_t span = static_cast<size_t>(end - base);

        using NtProtectVirtualMemoryFn = NTSTATUS(WINAPI*)(HANDLE, PVOID*, PSIZE_T, ULONG, PULONG);
        auto* ntProtect = reinterpret_cast<NtProtectVirtualMemoryFn>(
            GetProcAddress(GetModuleHandleA(XS("ntdll.dll").c_str()), XS("NtProtectVirtualMemory").c_str()));

        auto tryProtect = [&](DWORD requestedProtection) -> bool {
            DWORD old = 0;
            if (VirtualProtectEx(process, reinterpret_cast<void*>(base), span, requestedProtection, &old)) {
                if (oldProtect)
                    *oldProtect = old;
                if (protectedBase)
                    *protectedBase = base;
                if (protectedSize)
                    *protectedSize = span;
                return true;
            }

            if (!ntProtect)
                return false;

            PVOID ntBase = reinterpret_cast<PVOID>(base);
            SIZE_T ntSize = span;
            ULONG ntOld = 0;
            const NTSTATUS status = ntProtect(process, &ntBase, &ntSize, requestedProtection, &ntOld);
            if (status >= 0) {
                if (oldProtect)
                    *oldProtect = ntOld;
                if (protectedBase)
                    *protectedBase = reinterpret_cast<uintptr_t>(ntBase);
                if (protectedSize)
                    *protectedSize = static_cast<size_t>(ntSize);
                return true;
            }

            return false;
        };

        if (tryProtect(protection))
            return true;

        if (protection == PAGE_EXECUTE_READWRITE && tryProtect(PAGE_EXECUTE_WRITECOPY))
            return true;

        if (protection == PAGE_READWRITE && tryProtect(PAGE_WRITECOPY))
            return true;

        return false;
    }

    bool write_remote_protected(uintptr_t address, const void* data, size_t size) {
        DWORD oldProtect = 0;
        uintptr_t protectedBase = 0;
        size_t protectedSize = 0;
        const bool changedProtect = protect_remote_pages(address, size, PAGE_EXECUTE_READWRITE, &oldProtect, &protectedBase, &protectedSize);
        const bool wrote = write_remote(address, data, size);
        if (changedProtect) {
            DWORD ignored = 0;
            uintptr_t ignoredBase = 0;
            size_t ignoredSize = 0;
            protect_remote_pages(protectedBase, protectedSize, oldProtect, &ignored, &ignoredBase, &ignoredSize);
        }
        return wrote;
    }

    bool write_remote_data_protected(uintptr_t address, const void* data, size_t size) {
        DWORD oldProtect = 0;
        uintptr_t protectedBase = 0;
        size_t protectedSize = 0;
        const bool changedProtect = protect_remote_pages(address, size, PAGE_READWRITE, &oldProtect, &protectedBase, &protectedSize);
        const bool wrote = write_remote(address, data, size);
        if (changedProtect) {
            DWORD ignored = 0;
            uintptr_t ignoredBase = 0;
            size_t ignoredSize = 0;
            protect_remote_pages(protectedBase, protectedSize, oldProtect, &ignored, &ignoredBase, &ignoredSize);
        }
        return wrote;
    }

    void append_u64(std::vector<uint8_t>& code, uint64_t value) {
        const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
        code.insert(code.end(), bytes, bytes + sizeof(value));
    }

    void mark_valid_indirect_call_target(uintptr_t target) {
        if (!is_valid_remote(target) || !driver_ready())
            return;

        HANDLE process = Driver->Get_Handle();
        auto* kernel32 = GetModuleHandleA(XS("kernel32.dll").c_str());
        auto* kernelbase = GetModuleHandleA(XS("kernelbase.dll").c_str());
        auto* proc = kernel32 ? GetProcAddress(kernel32, XS("SetProcessValidCallTargets").c_str()) : nullptr;
        if (!proc && kernelbase)
            proc = GetProcAddress(kernelbase, XS("SetProcessValidCallTargets").c_str());
        if (!proc)
            return;

        using SetProcessValidCallTargetsFn = BOOL(WINAPI*)(HANDLE, PVOID, SIZE_T, ULONG, PCFG_CALL_TARGET_INFO);
        auto* setValidCallTargets = reinterpret_cast<SetProcessValidCallTargetsFn>(proc);

        const size_t pageSize = remote_page_size();
        const uintptr_t pageBase = target & ~(static_cast<uintptr_t>(pageSize) - 1);
        CFG_CALL_TARGET_INFO info{};
        info.Offset = target - pageBase;
        info.Flags = CFG_CALL_TARGET_VALID;
        setValidCallTargets(process, reinterpret_cast<void*>(pageBase), pageSize, 1, &info);
    }

    uintptr_t read_descriptor_fn(uintptr_t moduleBase, uintptr_t descriptorRva) {
        if (!moduleBase || !Driver)
            return 0;

        const uintptr_t function = Driver->Read<uintptr_t>(moduleBase + descriptorRva + kBoundFnOffset);
        return is_valid_remote(function) ? function : 0;
    }

    bool patch_descriptor_fn(uintptr_t moduleBase, uintptr_t descriptorRva, uintptr_t thunk) {
        if (!is_valid_remote(moduleBase) || !is_valid_remote(thunk))
            return false;

        const uintptr_t slot = moduleBase + descriptorRva + kBoundFnOffset;
        return write_remote_data_protected(slot, &thunk, sizeof(thunk));
    }

    bool ensure_remote_layout() {
        if (g_codeCaveBase && g_remoteState)
            return true;

        if (!driver_ready())
            return false;

        if (!g_remoteState)
            g_remoteState = allocate_remote_page(PAGE_READWRITE);
        if (!g_remoteState)
            return false;

        if (!g_codeCaveBase)
            g_codeCaveBase = find_image_code_cave(kAllocationSize);
        if (!g_codeCaveBase)
            return false;

        for (size_t index = 0; index < g_hooks.size(); ++index)
            g_hooks[index].thunk = g_codeCaveBase + kThunkOffsetBase + index * kThunkStride;

        RemotePurchaseState zeroState{};
        if (!write_remote(g_remoteState, &zeroState, sizeof(zeroState)))
            return false;

        return true;
    }

    std::vector<uint8_t> build_capture_thunk(uintptr_t stateAddress, uint64_t eventId, uintptr_t originalFn) {
        if (!is_valid_remote(stateAddress))
            return {};

        std::vector<uint8_t> code;
        code.reserve(80);

        code.insert(code.end(), { 0x49, 0xBA });
        append_u64(code, stateAddress);

        code.insert(code.end(), { 0x49, 0x89, 0x4A, 0x10 });
        code.insert(code.end(), { 0x49, 0x89, 0x52, 0x18 });
        code.insert(code.end(), { 0x4D, 0x89, 0x42, 0x20 });
        code.insert(code.end(), { 0x4D, 0x89, 0x4A, 0x28 });

        code.insert(code.end(), { 0x49, 0xBB });
        append_u64(code, eventId);
        code.insert(code.end(), { 0x4D, 0x89, 0x5A, 0x08 });
        code.insert(code.end(), { 0x49, 0xFF, 0x02 });

        // Tail-call to original: mov r11, originalFn; jmp r11
        code.insert(code.end(), { 0x49, 0xBB });
        append_u64(code, originalFn);
        code.insert(code.end(), { 0x41, 0xFF, 0xE3 });

        return code;
    }

    const char* event_name(EventId eventId) {
        switch (eventId) {
        case EventId::Bundle:
            return XS("SignalPromptBundlePurchaseFinished").c_str();
        case EventId::GamePass:
            return XS("SignalPromptGamePassPurchaseFinished").c_str();
        case EventId::Premium:
            return XS("SignalPromptPremiumPurchaseFinished").c_str();
        case EventId::Product:
            return XS("SignalPromptProductPurchaseFinished").c_str();
        case EventId::Purchase:
            return XS("SignalPromptPurchaseFinished").c_str();
        case EventId::Subscription:
            return XS("SignalPromptSubscriptionPurchaseFinished").c_str();
        case EventId::RobloxSubscription:
            return XS("SignalPromptRobloxSubscriptionPurchaseFinished").c_str();
        case EventId::Bulk:
            return XS("SignalPromptBulkPurchaseFinished").c_str();
        default:
            return XS("UnknownPurchaseSignal").c_str();
        }
    }

    bool same_event_payload(const RemotePurchaseState& left, const RemotePurchaseState& right) {
        return left.eventId == right.eventId
            && left.arg0 == right.arg0
            && left.arg1 == right.arg1
            && left.arg2 == right.arg2
            && left.arg3 == right.arg3;
    }

    bool should_skip_duplicate_event(const RemotePurchaseState& state) {
        const auto now = std::chrono::steady_clock::now();
        if (g_lastDeliveredAt.time_since_epoch().count() == 0)
            return false;

        if (now - g_lastDeliveredAt > kDuplicateWindow)
            return false;

        if (!same_event_payload(state, g_lastDeliveredEvent))
            return false;

        g_lastDeliveredAt = now;
        return true;
    }

    void remember_delivered_event(const RemotePurchaseState& state) {
        g_lastDeliveredEvent = state;
        g_lastDeliveredAt = std::chrono::steady_clock::now();
    }

    void consume_pending_event() {
        if (!g_remoteState)
            return;

        RemotePurchaseState state{};
        if (!read_remote(g_remoteState, &state, sizeof(state)))
            return;

        if (!state.sequence || state.sequence == g_lastPrintedSequence)
            return;

        g_lastPrintedSequence = state.sequence;

        if (should_skip_duplicate_event(state))
            return;

        remember_delivered_event(state);

        const auto id = static_cast<EventId>(state.eventId);
        char buf[160]{};

        // Developer products: if the prompt finished as "not purchased", re-fire
        // the finished signal as purchased so the game grants the item.
        if (id == EventId::Product) {
            if (state.arg3 == 0) {
                replay_product(state.arg0, state.arg1, state.arg2, true);
                std::snprintf(buf, sizeof(buf), XS("auto-accepted product %llu").c_str(),
                    (unsigned long long)state.arg2);
            } else {
                std::snprintf(buf, sizeof(buf), XS("product purchase %llu").c_str(),
                    (unsigned long long)state.arg2);
            }
            push_toast(buf);
        } else {
            std::snprintf(buf, sizeof(buf), XS("purchase: %s").c_str(), event_name(id));
            push_toast(buf);
        }

        CapturedPurchase purchase{};
        purchase.sequence = state.sequence;
        purchase.eventId = static_cast<uint64_t>(state.eventId);
        purchase.arg0 = state.arg0;
        purchase.arg1 = state.arg1;
        purchase.arg2 = state.arg2;
        purchase.arg3 = state.arg3;

        std::lock_guard<std::mutex> lock(g_purchaseMutex);
        g_capturedPurchases.push_back(purchase);
    }

    bool install_or_repair_hooks(uintptr_t moduleBase) {
        if (!ensure_remote_layout())
            return false;

        bool anyInstalled = false;
        for (size_t i = 0; i < g_hooks.size(); ++i) {
            auto& hook = g_hooks[i];
            const uintptr_t current = read_descriptor_fn(moduleBase, hook.descriptorRva);
            if (!current)
                continue;

            if (current == hook.thunk) {
                hook.installed = true;
                anyInstalled = true;
                continue;
            }

            g_originalFns[i] = current;

            const auto thunkCode = build_capture_thunk(g_remoteState, static_cast<uint64_t>(hook.eventId), current);
            if (thunkCode.empty())
                continue;

            if (!write_remote_protected(hook.thunk, thunkCode.data(), thunkCode.size()))
                continue;

            DWORD ignoredProtect = 0;
            uintptr_t ignoredBase = 0;
            size_t ignoredSize = 0;
            protect_remote_pages(hook.thunk, thunkCode.size(), PAGE_EXECUTE_READ, &ignoredProtect, &ignoredBase, &ignoredSize);
            FlushInstructionCache(Driver->Get_Handle(), reinterpret_cast<void*>(hook.thunk), thunkCode.size());
            mark_valid_indirect_call_target(hook.thunk);

            if (!patch_descriptor_fn(moduleBase, hook.descriptorRva, hook.thunk))
                continue;

            hook.installed = true;
            anyInstalled = true;
        }

        return anyInstalled;
    }
}

void thread() {
    while (true) {
        if (!Globals::Settings::Purchase_Notifier || !driver_ready()) {
            g_reportedReady = false;
            g_allHooksInstalled = false;
            g_installFailStreak = 0;
            std::this_thread::sleep_for(std::chrono::seconds(1));
            continue;
        }
        const uintptr_t moduleBase = static_cast<uintptr_t>(RobloxClient::ModuleBase(Driver.get()));
        if (!moduleBase) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            continue;
        }

        // Avoid re-patching every tick once hooks are up (that was hitching the toggle).
        if (g_allHooksInstalled) {
            // Cheap health check: if Roblox rebuilt a descriptor, reinstall.
            const uintptr_t probe = read_descriptor_fn(moduleBase, g_hooks[0].descriptorRva);
            if (probe && g_hooks[0].thunk && probe != g_hooks[0].thunk)
                g_allHooksInstalled = false;
        }

        if (!g_allHooksInstalled) {
            const bool installed = install_or_repair_hooks(moduleBase);
            int hooked = 0;
            for (const auto& h : g_hooks)
                if (h.installed)
                    ++hooked;
            g_allHooksInstalled = installed && hooked > 0;
            if (g_allHooksInstalled && !g_reportedReady) {
                g_reportedReady = true;
                char buf[96]{};
                std::snprintf(buf, sizeof(buf), XS("purchase notifier ready (%d hooks)").c_str(), hooked);
                push_toast(buf);
                g_installFailStreak = 0;
            } else if (!installed) {
                ++g_installFailStreak;
                if (g_installFailStreak == 3) {
                    push_toast(XS("purchase notifier: hooks failed (Roblox update?)").c_str());
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                continue;
            }
        }

        consume_pending_event();
        std::this_thread::sleep_for(g_allHooksInstalled ? kPollInterval : std::chrono::milliseconds(200));
    }
}

std::vector<CapturedPurchase> get_captured_purchases() {
    std::lock_guard<std::mutex> lock(g_purchaseMutex);
    return g_capturedPurchases;
}

std::vector<std::string> drain_toasts() {
    std::lock_guard<std::mutex> lock(g_toastMutex);
    std::vector<std::string> out;
    out.swap(g_toasts);
    return out;
}

void replay_product(uintptr_t context, uint64_t userId, uint64_t productId, bool purchased) {
    if (!driver_ready())
        return;

    const int hookIndex = static_cast<int>(EventId::Product) - 1;
    uintptr_t fn = g_originalFns[hookIndex];
    if (!is_valid_remote(fn)) {
        const uintptr_t moduleBase = static_cast<uintptr_t>(RobloxClient::ModuleBase(Driver.get()));
        if (moduleBase)
            fn = read_descriptor_fn(moduleBase, g_hooks[hookIndex].descriptorRva);
    }
    if (!is_valid_remote(fn)) {
        return;
    }

    uintptr_t stub = allocate_remote_page(PAGE_EXECUTE_READWRITE);
    if (!stub) {
        return;
    }

    std::vector<uint8_t> code;
    code.reserve(72);

    // sub rsp, 0x28 (shadow space + stack alignment per Windows x64 ABI)
    code.insert(code.end(), { 0x48, 0x83, 0xEC, 0x28 });

    // mov rcx, context (signal closure)
    code.insert(code.end(), { 0x48, 0xB9 });
    append_u64(code, context);

    // mov rdx, userId
    code.insert(code.end(), { 0x48, 0xBA });
    append_u64(code, userId);

    // mov r8, productId
    code.insert(code.end(), { 0x49, 0xB8 });
    append_u64(code, productId);

    // mov r9, purchased ? 1 : 0
    code.insert(code.end(), { 0x49, 0xB9 });
    append_u64(code, purchased ? 1 : 0);

    // mov rax, fn
    code.insert(code.end(), { 0x48, 0xB8 });
    append_u64(code, fn);

    // call rax
    code.insert(code.end(), { 0xFF, 0xD0 });

    // add rsp, 0x28
    code.insert(code.end(), { 0x48, 0x83, 0xC4, 0x28 });

    // ret
    code.push_back(0xC3);

    if (!write_remote(stub, code.data(), code.size())) {
        return;
    }

    HANDLE process = Driver->Get_Handle();
    FlushInstructionCache(process, reinterpret_cast<void*>(stub), code.size());
    mark_valid_indirect_call_target(stub);

    CreateRemoteThread(process, nullptr, 0,
        reinterpret_cast<LPTHREAD_START_ROUTINE>(stub),
        nullptr, 0, nullptr);
}

} // namespace purchase_notifier
