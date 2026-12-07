#define NOMINMAX
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "RaycastSilent.h"
#include "SilentAimSpread.h"
#include "Globals.hxx"
#include "Engine/Engine.h"
#include "Engine/Offsets/Offsets.h"
#include "Driver/Driver.h"
#include "Core/WebAuth/skStr.h"

#include <Windows.h>
#include <TlHelp32.h>
#include <vector>
#include <string>
#include <cstring>
#include <cstdio>
#include <mutex>
#include <chrono>
#include <cmath>
#include <thread>
#include <atomic>
#include <algorithm>
#include <initializer_list>

#pragma optimize("", off)

namespace RaycastSilent {
    namespace {

        const auto& k_ws_classdesc = Offsets::Instance::ClassDescriptor;
        const auto& k_ws_funclist = Offsets::ClassDescriptor::FunctionDescriptors;
        constexpr uintptr_t k_desc_name = 0x8;
        // Native fn ptr on FunctionDescriptor (live dump shows +0xB0, not 0x80/0x90).
        // Resolved at call time so runtime offset updates reach silent aim.
        inline uintptr_t k_desc_native() {
            return Offsets::WorldRoot::RaycastBoundFn
                ? Offsets::WorldRoot::RaycastBoundFn : 0xB0;
        }
        // Cave data block (r11). Stub LEAs rdx=origin*, r8=direction* (leave r9=params).
        constexpr uintptr_t k_off_ovr_origin = 0x10;
        constexpr uintptr_t k_off_ovr_direction = 0x1C;
        constexpr uintptr_t k_off_override_active = 0x28; // byte silent flag
        constexpr size_t k_data_block_bytes = 0x30;
        constexpr size_t k_stub_slot = 0x40;
        constexpr size_t k_max_hooks = 6;

        struct hooked_api_t {
            std::string name;
            uintptr_t stub_addr = 0;
            uintptr_t desc_native_addr = 0;
            uintptr_t real_native = 0;
            std::vector<uint8_t> stub_bytes;
        };

        uintptr_t g_cave = 0;
        uintptr_t g_data = 0;
        std::vector<hooked_api_t> g_hooks;
        int g_refcount = 0;
        bool g_armed = false;
        bool g_redirecting = false;
        std::uint64_t g_redir_count = 0;
        std::mutex g_mtx;
        char g_status[96] = "idle: hook not requested";

        std::atomic<uintptr_t> g_live_prim{ 0 };
        std::atomic<float> g_live_aim_x{ 0.f };
        std::atomic<float> g_live_aim_y{ 0.f };
        std::atomic<float> g_live_aim_z{ 0.f };
        std::atomic<bool> g_have_aim{ false };
        std::atomic<long long> g_last_arm_ms{ 0 };

        std::atomic<bool> g_writer_run{ false };
        std::thread g_writer;
        std::atomic<long long> g_last_attack_ms{ 0 };

        // Wallbang position-spoof (baseroblox method 1): pulse HRP to aim, restore.
        std::atomic<uintptr_t> s_spoof_hrp_prim{ 0 };
        std::atomic<bool> s_spoof_active{ false };
        float s_spoof_x = 0.f, s_spoof_y = 0.f, s_spoof_z = 0.f;
        std::mutex s_spoof_mtx;
        std::atomic<bool> s_spoof_thread_started{ false };

        void set_status(const char* s)
        {
            if (!s || !s[0]) return;
            size_t n = strlen(s);
            if (n >= sizeof(g_status)) n = sizeof(g_status) - 1;
            memcpy(g_status, s, n);
            g_status[n] = '\0';
        }

        bool connected()
        {
            return Driver && Driver->Get_Handle() != nullptr;
        }

        bool ok_addr(uintptr_t a)
        {
            return a >= 0x10000ull && a < 0x00007FFFFFFFFFFFull;
        }

        std::string read_sso(uintptr_t sso)
        {
            if (!sso || !connected()) return {};
            int sz = Driver->Read<int>(sso + 0x10);
            if (sz <= 0 || sz > 512) return {};
            uintptr_t ptr = (sz >= 16) ? Driver->Read<uintptr_t>(sso) : sso;
            if (!ptr) return {};
            std::string s(static_cast<size_t>(sz), '\0');
            if (Driver->ReadRaw(ptr, s.data(), static_cast<size_t>(sz)) != static_cast<size_t>(sz))
                return {};
            return s;
        }

        uintptr_t find_module(const wchar_t* name, size_t* out_size = nullptr)
        {
            if (!connected() || !name) return 0;
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, Driver->Get_Process());
            if (snap == INVALID_HANDLE_VALUE) return 0;
            MODULEENTRY32W me{};
            me.dwSize = sizeof(me);
            uintptr_t out = 0;
            if (Module32FirstW(snap, &me))
            {
                do
                {
                    if (_wcsicmp(me.szModule, name) == 0)
                    {
                        out = reinterpret_cast<uintptr_t>(me.modBaseAddr);
                        if (out_size) *out_size = static_cast<size_t>(me.modBaseSize);
                        break;
                    }
                } while (Module32NextW(snap, &me));
            }
            CloseHandle(snap);
            return out;
        }

        bool region_is_padding(uintptr_t a, size_t n)
        {
            std::vector<uint8_t> buf(n);
            if (Driver->ReadRaw(a, buf.data(), n) != n)
                return false;
            for (auto b : buf)
            {
                if (b != 0xCC && b != 0x00 && b != 0x90)
                    return false;
            }
            return true;
        }

        bool mark_cfg(uintptr_t target)
        {
            if (!ok_addr(target) || !connected())
                return false;

            using Fn = BOOL(WINAPI*)(HANDLE, PVOID, SIZE_T, ULONG, PVOID);
            static Fn set_targets = nullptr;
            static bool resolved = false;
            if (!resolved)
            {
                resolved = true;
                // kernelbase first (CallGate) — kernel32 forwarder can be stubbed.
                HMODULE mod = GetModuleHandleW(L"kernelbase.dll");
                if (!mod)
                    mod = GetModuleHandleW(L"kernel32.dll");
                if (mod)
                    set_targets = reinterpret_cast<Fn>(GetProcAddress(mod, "SetProcessValidCallTargets"));
            }
            if (!set_targets)
                return false;

            SYSTEM_INFO si{};
            GetSystemInfo(&si);
            const size_t page = si.dwPageSize ? static_cast<size_t>(si.dwPageSize) : 0x1000u;
            struct { ULONG_PTR Offset; ULONG Flags; } info{};
            info.Offset = target & (page - 1);
            info.Flags = 0x00000001u; // CFG_CALL_TARGET_VALID
            return set_targets(
                Driver->Get_Handle(),
                reinterpret_cast<void*>(target & ~static_cast<uintptr_t>(page - 1)),
                page, 1, &info) != FALSE;
        }

        // Prefer system-DLL padding (same strategy as CallGate). Patching Roblox
        // .text + VirtualProtectEx is a common Byfron trip the moment the hook arms.
        uintptr_t dig_cave(const wchar_t* mod_name, size_t need)
        {
            size_t mod_size = 0;
            uintptr_t base = find_module(mod_name, &mod_size);
            if (!base || !mod_size) return 0;

            IMAGE_DOS_HEADER dos{};
            if (Driver->ReadRaw(base, &dos, sizeof(dos)) != sizeof(dos) || dos.e_magic != IMAGE_DOS_SIGNATURE)
                return 0;
            IMAGE_NT_HEADERS64 nt{};
            if (Driver->ReadRaw(base + static_cast<uintptr_t>(dos.e_lfanew), &nt, sizeof(nt)) != sizeof(nt)
                || nt.Signature != IMAGE_NT_SIGNATURE)
                return 0;

            const uintptr_t sec_addr = base + static_cast<uintptr_t>(dos.e_lfanew)
                + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
            for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; ++i)
            {
                IMAGE_SECTION_HEADER sh{};
                if (Driver->ReadRaw(sec_addr + i * sizeof(sh), &sh, sizeof(sh)) != sizeof(sh))
                    continue;
                const bool exec = (sh.Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0;
                if (!exec) continue;
                const uintptr_t sec_base = base + sh.VirtualAddress;
                const size_t sec_size = sh.Misc.VirtualSize ? sh.Misc.VirtualSize : sh.SizeOfRawData;
                if (sec_size < need + 64) continue;

                for (size_t off = sec_size - need; off > 0x100; off -= 16)
                {
                    const uintptr_t cand = (sec_base + off + 0x0F) & ~static_cast<uintptr_t>(0x0F);
                    if (cand + need > sec_base + sec_size)
                        continue;
                    if (!region_is_padding(cand, need))
                        continue;
                    DWORD old = 0;
                    if (!VirtualProtectEx(Driver->Get_Handle(), reinterpret_cast<void*>(cand), need,
                        PAGE_EXECUTE_READWRITE, &old))
                        continue;
                    return cand;
                }
            }
            return 0;
        }

        uintptr_t dig_safe_cave(size_t need)
        {
            // System DLLs first — CallGate order. Never touch RobloxPlayerBeta .text.
            static const wchar_t* k_prefs[] = {
                L"winsta.dll", L"win32u.dll", L"uxtheme.dll", L"dwmapi.dll",
                L"msctf.dll", L"TextInputFramework.dll", L"CoreMessaging.dll",
                L"dxgi.dll",
            };
            for (const wchar_t* name : k_prefs)
            {
                if (uintptr_t c = dig_cave(name, need))
                    return c;
            }
            return 0;
        }

        void push_bytes(std::vector<uint8_t>& code, std::initializer_list<uint8_t> bytes)
        {
            for (auto b : bytes)
                code.push_back(b);
        }

        void push_u64(std::vector<uint8_t>& code, uint64_t value)
        {
            for (int i = 0; i < 8; ++i)
                code.push_back(static_cast<uint8_t>(value >> (i * 8)));
        }

        // Workspace:Raycast only. FindPartOnRay* use a different ABI (Ray object) —
        // hooking them with this stub crashes the camera/physics path immediately.
        //
        // Win64 thiscall: rcx=this, rdx=origin*, r8=direction*, r9=params*.
        // Older stubs LEA'd r8/r9 (origin/dir) and left rdx alone — that fed the
        // camera world position into the direction slot and flings/locks upward
        // (especially on Rivals OTS camera rays while LMB is held).
        std::vector<uint8_t> build_stub(uintptr_t data_block, uintptr_t original)
        {
            std::vector<uint8_t> code;
            code.reserve(48);

            push_bytes(code, { 0x49, 0xBB });
            push_u64(code, data_block);

            push_bytes(code, { 0x41, 0x80, 0x7B, static_cast<uint8_t>(k_off_override_active), 0x00 });
            push_bytes(code, { 0x74, 0x08 });
            // lea rdx, [r11+origin]
            push_bytes(code, { 0x49, 0x8D, 0x53, static_cast<uint8_t>(k_off_ovr_origin) });
            // lea r8,  [r11+direction]
            push_bytes(code, { 0x4D, 0x8D, 0x43, static_cast<uint8_t>(k_off_ovr_direction) });

            push_bytes(code, { 0x48, 0xB8 });
            push_u64(code, original);
            push_bytes(code, { 0xFF, 0xE0 });
            return code;
        }

        bool looks_like_module_addr(uintptr_t address)
        {
            return address >= 0x7FF000000000ULL && address <= 0x7FFFFFFF0000ULL && (address & 0xF) == 0;
        }

        // True only for real x64 code — rejects .rdata / pointer tables that sit in the image.
        bool looks_like_code(uintptr_t address)
        {
            if (!looks_like_module_addr(address) || !connected())
                return false;
            uint8_t p[16]{};
            if (Driver->ReadRaw(address, p, sizeof(p)) != sizeof(p))
                return false;
            // Data often starts with another canonical module pointer.
            uintptr_t as_ptr = 0;
            std::memcpy(&as_ptr, p, sizeof(as_ptr));
            if (looks_like_module_addr(as_ptr))
                return false;
            if (p[0] == 0x00 || p[0] == 0xCC || p[0] == 0xFF)
                return false;
            // Common MSVC / clang prologues seen on Workspace natives.
            if (p[0] == 0x48 || p[0] == 0x4C || p[0] == 0x40 || p[0] == 0x41
                || p[0] == 0x55 || p[0] == 0x53 || p[0] == 0x56 || p[0] == 0x57
                || p[0] == 0x44 || p[0] == 0x45)
                return true;
            return false;
        }

        bool looks_like_our_stub(const uint8_t* probe)
        {
            return (probe[0] == 0x49 && probe[1] == 0xBB) || (probe[0] == 0x48 && probe[1] == 0xB8);
        }

        uintptr_t resolve_native(uintptr_t candidate)
        {
            if (!candidate)
                return 0;

            // Direct FunctionDescriptor slot → real code.
            if (looks_like_code(candidate))
                return candidate;

            uint8_t probe[48]{};
            if (Driver->ReadRaw(candidate, probe, sizeof(probe)) != sizeof(probe))
                return 0;

            // Already hooked by us — peel original out of the stub.
            if (!looks_like_our_stub(probe))
                return 0;

            if (probe[0] == 0x49 && probe[1] == 0xBB) {
                // Current Raycast stub: je +8 then two LEAs → original at offset 25.
                // Legacy find_part stub (je +4, one LEA) → original at offset 21.
                const bool legacy_find_part = (probe[15] == 0x74 && probe[16] == 0x04);
                const size_t orig_off = legacy_find_part ? 21 : 25;
                if (orig_off + 8 > sizeof(probe) || probe[orig_off] != 0x48 || probe[orig_off + 1] != 0xB8)
                    return 0;
                uintptr_t original = 0;
                std::memcpy(&original, probe + orig_off + 2, sizeof(original));
                return looks_like_code(original) ? original : 0;
            }

            // Prior cave: mov rax, imm64 …
            uintptr_t old_block = 0;
            std::memcpy(&old_block, probe + 2, sizeof(old_block));
            if (!old_block)
                return 0;

            uint8_t scrub[0x19]{};
            Driver->WriteRaw(old_block + k_off_ovr_origin, scrub, sizeof(scrub));
            std::uint8_t zero = 0;
            Driver->WriteRaw(old_block + k_off_override_active, &zero, sizeof(zero));

            uintptr_t real = Driver->Read<uintptr_t>(old_block);
            return looks_like_code(real) ? real : 0;
        }

        bool resolve_descriptor(
            const std::string& target_name,
            uintptr_t flist,
            uintptr_t& out_desc,
            uintptr_t& out_native,
            uintptr_t& out_slot)
        {
            out_desc = 0;
            out_native = 0;
            out_slot = 0;

            for (int i = 0; i < 256; ++i) {
                uintptr_t desc = Driver->Read<uintptr_t>(flist + static_cast<uintptr_t>(i) * 8);
                if (!desc)
                    continue;

                uintptr_t name_sso = Driver->Read<uintptr_t>(desc + k_desc_name);
                if (!name_sso)
                    continue;
                if (read_sso(name_sso) != target_name)
                    continue;

                // Prefer known BoundFn slot (+0xB0), then scan for real code only.
                uintptr_t resolved = resolve_native(Driver->Read<uintptr_t>(desc + k_desc_native()));
                uintptr_t slot = k_desc_native();

                if (!resolved) {
                    for (uintptr_t noff = 0x50; noff <= 0xC0; noff += 8) {
                        if (noff == k_desc_native())
                            continue;
                        uintptr_t r = resolve_native(Driver->Read<uintptr_t>(desc + noff));
                        if (r) {
                            resolved = r;
                            slot = noff;
                            break;
                        }
                    }
                }

                if (!resolved || !looks_like_code(resolved))
                    return false;

                out_desc = desc;
                out_native = resolved;
                out_slot = slot;
                return true;
            }
            return false;
        }

        void clear_state()
        {
            g_armed = false;
            g_cave = 0;
            g_data = 0;
            g_hooks.clear();
            g_redirecting = false;
        }

        void uninstall_locked()
        {
            if (!g_armed) {
                g_refcount = 0;
                clear_state();
                return;
            }

            if (g_data && connected()) {
                uint8_t scrub[0x19]{};
                Driver->WriteRaw(g_data + k_off_ovr_origin, scrub, sizeof(scrub));
            }

            if (connected()) {
                for (const auto& h : g_hooks) {
                    if (!h.desc_native_addr || !h.real_native)
                        continue;
                    if (Driver->Read<uintptr_t>(h.desc_native_addr) != h.stub_addr)
                        continue;
                    Driver->WriteRaw(h.desc_native_addr, &h.real_native, sizeof(h.real_native));
                }
            }

            g_refcount = 0;
            clear_state();
            set_status(XS("idle: hook removed").c_str());
        }

        uintptr_t roblox_image_base()
        {
            static const wchar_t* k_mods[] = {
                L"RobloxPlayerBeta.exe",
                L"Windows10Universal.exe",
                L"RobloxPlayerBeta.dll",
            };
            for (const wchar_t* mod : k_mods) {
                if (uintptr_t base = find_module(mod))
                    return base;
            }
            return 0;
        }

        bool already_hooks_native(const std::vector<hooked_api_t>& hooks, uintptr_t native)
        {
            for (const auto& h : hooks) {
                if (h.real_native == native)
                    return true;
            }
            return false;
        }

        bool resolve_native_on_desc(uintptr_t desc, uintptr_t& out_native, uintptr_t& out_slot)
        {
            out_native = 0;
            out_slot = 0;
            if (!desc)
                return false;
            uintptr_t resolved = resolve_native(Driver->Read<uintptr_t>(desc + k_desc_native()));
            uintptr_t slot = k_desc_native();
            if (!resolved) {
                for (uintptr_t noff = 0x50; noff <= 0xC0; noff += 8) {
                    if (noff == k_desc_native())
                        continue;
                    uintptr_t r = resolve_native(Driver->Read<uintptr_t>(desc + noff));
                    if (r) {
                        resolved = r;
                        slot = noff;
                        break;
                    }
                }
            }
            if (!resolved || !looks_like_code(resolved))
                return false;
            out_native = resolved;
            out_slot = slot;
            return true;
        }

        bool attach_hook(uintptr_t cave, uintptr_t data_block, const std::string& api_name,
            uintptr_t desc, uintptr_t native, uintptr_t slot, uintptr_t stub_slot_off,
            std::vector<hooked_api_t>& out_hooks)
        {
            if (!looks_like_code(native))
                return false;

            hooked_api_t h{};
            h.name = api_name;
            h.real_native = native;
            h.desc_native_addr = desc + slot;
            h.stub_addr = cave + stub_slot_off;

            auto stub = build_stub(data_block, native);
            if (stub.size() > k_stub_slot)
                return false;
            if (Driver->WriteRaw(h.stub_addr, stub.data(), stub.size()) != stub.size())
                return false;

            if (!mark_cfg(h.stub_addr)) {
                // Still try — some builds lack the API; call may CFG-fault if so.
            }
            FlushInstructionCache(Driver->Get_Handle(), reinterpret_cast<void*>(h.stub_addr), stub.size());

            const uintptr_t prev_slot = Driver->Read<uintptr_t>(h.desc_native_addr);
            if (Driver->WriteRaw(h.desc_native_addr, &h.stub_addr, sizeof(h.stub_addr)) != sizeof(h.stub_addr)
                || Driver->Read<uintptr_t>(h.desc_native_addr) != h.stub_addr)
            {
                if (prev_slot)
                    Driver->WriteRaw(h.desc_native_addr, &prev_slot, sizeof(prev_slot));
                return false;
            }

            h.stub_bytes = std::move(stub);
            out_hooks.push_back(std::move(h));
            return true;
        }

        bool try_hook_named(uintptr_t cave, uintptr_t flist, const std::string& api_name,
            std::vector<hooked_api_t>& hooks)
        {
            if (hooks.size() >= k_max_hooks)
                return false;
            uintptr_t desc = 0, native = 0, slot = 0;
            if (!resolve_descriptor(api_name, flist, desc, native, slot))
                return false;
            if (already_hooks_native(hooks, native))
                return false;
            const uintptr_t stub_off = 0x40 + hooks.size() * k_stub_slot;
            return attach_hook(cave, cave, api_name, desc, native, slot, stub_off, hooks);
        }

        bool try_hook_desc_rva(uintptr_t cave, uintptr_t image, uintptr_t desc_rva,
            const std::string& label, std::vector<hooked_api_t>& hooks)
        {
            if (!image || !desc_rva || hooks.size() >= k_max_hooks)
                return false;
            uintptr_t native = 0, slot = 0;
            const uintptr_t desc = image + desc_rva;
            if (!resolve_native_on_desc(desc, native, slot))
                return false;
            if (already_hooks_native(hooks, native))
                return false;
            const uintptr_t stub_off = 0x40 + hooks.size() * k_stub_slot;
            return attach_hook(cave, cave, label, desc, native, slot, stub_off, hooks);
        }

        bool install_locked()
        {
            if (g_armed)
                return true;
            if (!connected() || !Globals::Workspace.Address) {
                set_status(XS("install: no workspace").c_str());
                return false;
            }

            static const std::string k_raycast = XS("Raycast");
            static const std::string k_blockcast = XS("Blockcast");
            static const std::string k_shapecast = XS("Shapecast");
            static const std::string k_spherecast = XS("Spherecast");

            uintptr_t workspace = Globals::Workspace.Address;
            uintptr_t class_desc = Driver->Read<uintptr_t>(workspace + k_ws_classdesc);
            uintptr_t flist = class_desc
                ? Driver->Read<uintptr_t>(class_desc + k_ws_funclist) : 0;

            const size_t cave_need =
                0x40 + static_cast<size_t>(k_max_hooks) * k_stub_slot;
            uintptr_t cave = dig_safe_cave(cave_need);
            if (!cave) {
                set_status(XS("install: no safe cave").c_str());
                return false;
            }

            uint8_t zero_block[k_data_block_bytes]{};
            if (Driver->WriteRaw(cave, zero_block, sizeof(zero_block)) != sizeof(zero_block)) {
                set_status(XS("install: data wipe fail").c_str());
                return false;
            }

            std::vector<hooked_api_t> hooks;
            if (flist) {
                try_hook_named(cave, flist, k_raycast, hooks);
                try_hook_named(cave, flist, k_blockcast, hooks);
                try_hook_named(cave, flist, k_shapecast, hooks);
                try_hook_named(cave, flist, k_spherecast, hooks);
            }

            if (hooks.empty()) {
                const uintptr_t image = roblox_image_base();
                if (image) {
                    try_hook_desc_rva(cave, image, Offsets::WorldRoot::RaycastBoundDesc, k_raycast, hooks);
                    try_hook_desc_rva(cave, image, Offsets::Blockcast::BlockcastBoundDesc, k_blockcast, hooks);
                    try_hook_desc_rva(cave, image, Offsets::WorldRoot::ShapecastDescriptorRva, k_shapecast, hooks);
                    try_hook_desc_rva(cave, image, Offsets::Spherecast::SpherecastBoundDesc, k_spherecast, hooks);
                }
            }

            if (hooks.empty()) {
                set_status(flist ? XS("install: no Raycast api").c_str()
                                 : XS("install: no classdesc").c_str());
                return false;
            }

            g_cave = cave;
            g_data = cave;
            g_hooks = std::move(hooks);
            g_armed = true;
            g_redirecting = false;

            char msg[96];
            snprintf(msg, sizeof(msg), "installed %zu cast hook(s)", g_hooks.size());
            set_status(msg);
            return true;
        }

        bool hook()
        {
            std::lock_guard<std::mutex> lock(g_mtx);
            g_refcount++;
            if (g_refcount == 1) {
                if (!install_locked()) {
                    g_refcount--;
                    return false;
                }
            }
            if (g_armed) {
                for (const auto& h : g_hooks) {
                    if (!h.desc_native_addr || !h.stub_addr)
                        continue;
                    uintptr_t cur = Driver->Read<uintptr_t>(h.desc_native_addr);
                    if (cur != 0 && cur != h.stub_addr)
                        Driver->WriteRaw(h.desc_native_addr, &h.stub_addr, sizeof(h.stub_addr));
                }
            }
            return true;
        }

        void unhook()
        {
            std::lock_guard<std::mutex> lock(g_mtx);
            if (g_refcount <= 0) {
                if (g_armed)
                    uninstall_locked();
                return;
            }
            --g_refcount;
            if (g_refcount == 0)
                uninstall_locked();
        }

        void redirect(const SDK::Vector3& origin, const SDK::Vector3& direction)
        {
            std::lock_guard<std::mutex> lock(g_mtx);
            if (!g_armed || !g_data) return;

            // Write OUR origin/dir only — stub LEAs here; caller ray buffers stay untouched.
            uint8_t blob[0x19]{};
            std::memcpy(blob + 0x00, &origin.x, sizeof(float) * 3);
            std::memcpy(blob + 0x0C, &direction.x, sizeof(float) * 3);
            blob[0x18] = 1;
            Driver->WriteRaw(g_data + k_off_ovr_origin, blob, sizeof(blob));

            g_redirecting = true;
            g_redir_count++;
        }

        void clear_hook_flag()
        {
            std::lock_guard<std::mutex> lock(g_mtx);
            if (!g_armed || !g_data) return;
            const uint8_t zero = 0;
            Driver->WriteRaw(g_data + k_off_override_active, &zero, sizeof(zero));
            g_redirecting = false;
        }

        void restore_position_spoof()
        {
            s_spoof_active.store(false, std::memory_order_relaxed);
            s_spoof_hrp_prim.store(0, std::memory_order_relaxed);
        }

        void position_spoof_worker()
        {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

            LARGE_INTEGER freq{};
            QueryPerformanceFrequency(&freq);
            const long long pulse_ticks = freq.QuadPart * 3 / 10000; // 0.3ms

            while (true)
            {
                if (!s_spoof_active.load(std::memory_order_relaxed)
                    || s_spoof_hrp_prim.load(std::memory_order_relaxed) == 0
                    || !Globals::Settings::Silent_Aim_Wallbang
                    || Globals::Settings::Silent_Aim_Wallbang_Method != 1)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    continue;
                }

                uintptr_t prim = 0;
                float sx = 0.f, sy = 0.f, sz = 0.f;
                {
                    std::lock_guard<std::mutex> lk(s_spoof_mtx);
                    prim = s_spoof_hrp_prim.load(std::memory_order_relaxed);
                    sx = s_spoof_x; sy = s_spoof_y; sz = s_spoof_z;
                }
                if (!prim || !connected())
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    continue;
                }

                SDK::Vector3 real_pos = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Position);
                SDK::Vector3 spoof_pos{ sx, sy, sz };
                Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, spoof_pos);

                LARGE_INTEGER start{}, now{};
                QueryPerformanceCounter(&start);
                do { QueryPerformanceCounter(&now); } while ((now.QuadPart - start.QuadPart) < pulse_ticks);

                Driver->Write<SDK::Vector3>(prim + Offsets::Primitive::Position, real_pos);
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
            }
        }

        void ensure_spoof_thread()
        {
            if (s_spoof_thread_started.exchange(true, std::memory_order_acq_rel))
                return;
            try
            {
                std::thread(position_spoof_worker).detach();
            }
            catch (...)
            {
                s_spoof_thread_started.store(false, std::memory_order_release);
            }
        }

        void force_stop()
        {
            g_live_prim.store(0, std::memory_order_relaxed);
            g_have_aim.store(false, std::memory_order_relaxed);
            g_last_attack_ms.store(0, std::memory_order_relaxed);
            clear_hook_flag();
            restore_position_spoof();
        }

        long long now_ms()
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
        }

        bool attack_held()
        {
            // LMB only — RMB/ADS must not redirect or camera zoom rays get yanked.
            return (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        }

        bool in_shot_window()
        {
            const long long now = now_ms();
            if (attack_held())
                g_last_attack_ms.store(now, std::memory_order_relaxed);
            if (attack_held())
                return true;
            // Tight grace for pellet tools only; wide windows hijack camera zoom / physics rays.
            const long long last = g_last_attack_ms.load(std::memory_order_relaxed);
            return g_have_aim.load(std::memory_order_relaxed) && last != 0
                && (now - last) >= 0 && (now - last) < 160;
        }

        bool should_redirect(uintptr_t prim)
        {
            // Never leave override on while idle — Workspace raycasts drive camera zoom.
            return Globals::Settings::Silent_Aim
                && Globals::Settings::Silent_Aim_Key_Active
                && prim != 0
                && g_have_aim.load(std::memory_order_relaxed)
                && in_shot_window();
        }

        SDK::Vector3 resolve_aim(uintptr_t prim)
        {
            SDK::Vector3 live = Driver->Read<SDK::Vector3>(prim + Offsets::Primitive::Position);
            SDK::Vector3 aim = live;

            if (g_have_aim.load(std::memory_order_relaxed))
            {
                aim.x = g_live_aim_x.load(std::memory_order_relaxed);
                aim.y = g_live_aim_y.load(std::memory_order_relaxed);
                aim.z = g_live_aim_z.load(std::memory_order_relaxed);
            }

            if (!std::isfinite(aim.x) || !std::isfinite(aim.y) || !std::isfinite(aim.z)
                || (aim.x == 0.f && aim.y == 0.f && aim.z == 0.f))
            {
                aim = live;
            }

            // Extra live lead only when prediction is enabled — a fixed lead with
            // prediction off aims above heads / into the sky on fast vertical maps.
            if (Globals::Settings::Silent_Aim_Prediction)
            {
                SDK::Vector3 vel = Driver->Read<SDK::Vector3>(
                    prim + Offsets::Primitive::AssemblyLinearVelocity);
                if (std::isfinite(vel.x) && std::isfinite(vel.y) && std::isfinite(vel.z))
                {
                    float mx = Globals::Settings::Silent_Aim_Prediction_X;
                    float my = Globals::Settings::Silent_Aim_Prediction_Y;
                    float mz = Globals::Settings::Silent_Aim_Prediction_Z;
                    if (!(mx > 0.f)) mx = 0.12f;
                    if (!(my > 0.f)) my = 0.12f;
                    if (!(mz > 0.f)) mz = 0.12f;
                    const float tick = 0.08f;
                    SDK::Vector3 lead{ vel.x * tick * mx, vel.y * tick * my, vel.z * tick * mz };
                    const float lead_len = lead.magnitude();
                    if (std::isfinite(lead_len) && lead_len > 0.f)
                    {
                        if (lead_len > 12.f)
                            lead = lead * (12.f / lead_len);
                        aim = aim + lead;
                    }
                }
            }
            return aim;
        }

        void writer_loop()
        {
            bool was_on = false;
            while (g_writer_run.load(std::memory_order_acquire))
            {
                const uintptr_t prim = g_live_prim.load(std::memory_order_relaxed);
                if (should_redirect(prim) && connected() && Globals::Camera.Address)
                {
                    SDK::Vector3 origin = Driver->Read<SDK::Vector3>(
                        Globals::Camera.Address + Offsets::Camera::Position);
                    SDK::Vector3 aim = resolve_aim(prim);
                    if (std::isfinite(origin.x) && std::isfinite(origin.y) && std::isfinite(origin.z)
                        && std::isfinite(aim.x) && std::isfinite(aim.y) && std::isfinite(aim.z)
                        && !(aim.x == 0.f && aim.y == 0.f && aim.z == 0.f)
                        && !(origin.x == 0.f && origin.y == 0.f && origin.z == 0.f))
                    {
                        SDK::Vector3 dir{
                            aim.x - origin.x,
                            aim.y - origin.y,
                            aim.z - origin.z
                        };
                        float len = dir.magnitude();
                        if (std::isfinite(len) && len > 0.01f)
                        {
                            // Wallbang (engine): start ray just before the target so walls don't block
                            // (same idea as baseroblox reserved-flag thunk + scale 1.15).
                            if (Globals::Settings::Silent_Aim_Wallbang)
                            {
                                const float scale = 1.15f;
                                const float inv = 1.f / len;
                                SDK::Vector3 ndir{ dir.x * inv, dir.y * inv, dir.z * inv };
                                origin = {
                                    aim.x - ndir.x * scale,
                                    aim.y - ndir.y * scale,
                                    aim.z - ndir.z * scale
                                };
                                dir = { aim.x - origin.x, aim.y - origin.y, aim.z - origin.z };
                                len = dir.magnitude();
                                if (!(std::isfinite(len) && len > 0.01f))
                                {
                                    std::this_thread::sleep_for(std::chrono::milliseconds(0));
                                    continue;
                                }
                            }
                            if (SilentAimSpread::EquippedToolIsShotgun())
                            {
                                const SDK::Vector3 spread = SilentAimSpread::GenerateSpread(1.f);
                                dir.x += spread.x;
                                dir.y += spread.y;
                                dir.z += spread.z;
                                len = dir.magnitude();
                                if (!(std::isfinite(len) && len > 0.01f))
                                {
                                    std::this_thread::sleep_for(std::chrono::milliseconds(0));
                                    continue;
                                }
                            }
                            const float dist_to_target = (aim - origin).magnitude();
                            float ray_len = (std::max)(len, dist_to_target + 8.f);
                            ray_len = (std::min)(ray_len, 1024.f);
                            ray_len = (std::max)(ray_len, 32.f);
                            const float inv = 1.f / len;
                            dir = { dir.x * inv * ray_len, dir.y * inv * ray_len, dir.z * inv * ray_len };
                            if (!std::isfinite(dir.x) || !std::isfinite(dir.y) || !std::isfinite(dir.z))
                            {
                                std::this_thread::sleep_for(std::chrono::milliseconds(0));
                                continue;
                            }
                            redirect(origin, dir);
                            was_on = true;
                            std::this_thread::sleep_for(std::chrono::milliseconds(0));
                            continue;
                        }
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(0));
                }
                else
                {
                    if (was_on)
                    {
                        clear_hook_flag();
                        was_on = false;
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            }
        }

        void ensure_writer()
        {
            if (g_writer_run.load(std::memory_order_acquire))
                return;
            g_writer_run.store(true, std::memory_order_release);
            try
            {
                g_writer = std::thread(writer_loop);
                g_writer.detach();
            }
            catch (...)
            {
                g_writer_run.store(false, std::memory_order_release);
            }
        }

    } // anon

    bool Install()
    {
        const bool ok = hook();
        if (ok)
            ensure_writer();
        return ok;
    }

    void Remove()
    {
        force_stop();
        {
            std::lock_guard<std::mutex> lock(g_mtx);
            g_refcount = 0;
            uninstall_locked();
        }
    }

    void Ensure(bool want)
    {
        const bool armed = [] {
            std::lock_guard<std::mutex> lock(g_mtx);
            return g_armed;
        }();
        if (want)
        {
            if (!armed)
                Install();
            ensure_writer();
        }
        else if (armed)
        {
            Remove();
        }
        else
        {
            force_stop();
        }
    }

    void SetPositionSpoof(bool on, std::uintptr_t local_hrp_prim, float x, float y, float z)
    {
        if (!on || !ok_addr(local_hrp_prim))
        {
            restore_position_spoof();
            return;
        }
        ensure_spoof_thread();
        std::lock_guard<std::mutex> lk(s_spoof_mtx);
        s_spoof_hrp_prim.store(local_hrp_prim, std::memory_order_relaxed);
        s_spoof_x = x;
        s_spoof_y = y;
        s_spoof_z = z;
        s_spoof_active.store(true, std::memory_order_relaxed);
    }

    void Arm(std::uintptr_t prim, float aim_x, float aim_y, float aim_z)
    {
        if (!ok_addr(prim)
            || !std::isfinite(aim_x) || !std::isfinite(aim_y) || !std::isfinite(aim_z))
        {
            if (!in_shot_window())
                force_stop();
            return;
        }
        ensure_writer();
        g_live_prim.store(prim, std::memory_order_relaxed);
        g_live_aim_x.store(aim_x, std::memory_order_relaxed);
        g_live_aim_y.store(aim_y, std::memory_order_relaxed);
        g_live_aim_z.store(aim_z, std::memory_order_relaxed);
        g_have_aim.store(true, std::memory_order_relaxed);
        g_last_arm_ms.store(now_ms(), std::memory_order_relaxed);

        // Position-spoof wallbang teleports local HRP to the aim point and can
        // fling you into the air (Rivals). Keep it off — engine ray origin
        // spoof (method 0) is enough for wallbang.
        restore_position_spoof();

        set_status(XS("aiming: redirect").c_str());
    }

    void Passthrough()
    {
        // Keep target primed, but drop override immediately when not firing
        // so camera collision rays stay untouched.
        if (should_redirect(g_live_prim.load(std::memory_order_relaxed)))
            return;
        clear_hook_flag();
        g_have_aim.store(false, std::memory_order_relaxed);
        g_live_prim.store(0, std::memory_order_relaxed);
        restore_position_spoof();
    }

}

#pragma optimize("", on)
