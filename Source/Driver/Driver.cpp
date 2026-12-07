#include "Driver.h"
#include "core/memory/Memory.h"
#include "Core/WebAuth/skStr.h"

#include <psapi.h>

#pragma comment(lib, "psapi.lib")

#pragma optimize("", off)

namespace
{
    void EnableSeDebug()
    {
        HANDLE tok = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok))
            return;
        TOKEN_PRIVILEGES tp{};
        tp.PrivilegeCount = 1;
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        if (LookupPrivilegeValueA(nullptr, SE_DEBUG_NAME, &tp.Privileges[0].Luid))
            AdjustTokenPrivileges(tok, FALSE, &tp, sizeof(tp), nullptr, nullptr);
        CloseHandle(tok);
    }

    HANDLE OpenRoblox(DWORD pid)
    {
        if (!pid)
            return nullptr;
        constexpr DWORD kFull = PROCESS_ALL_ACCESS;
        constexpr DWORD kMin =
            PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION |
            PROCESS_QUERY_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION;
        HANDLE h = OpenProcess(kFull, FALSE, pid);
        if (h)
            return h;
        return OpenProcess(kMin, FALSE, pid);
    }

    SIZE_T ProcessWorkingSet(DWORD pid)
    {
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h)
            return 0;
        PROCESS_MEMORY_COUNTERS pmc{};
        pmc.cb = sizeof(pmc);
        SIZE_T ws = 0;
        if (GetProcessMemoryInfo(h, &pmc, sizeof(pmc)))
            ws = pmc.WorkingSetSize;
        CloseHandle(h);
        return ws;
    }
}

extern "C" intptr_t Driver_ReadVirtualMemory(
    HANDLE ProcessHandle,
    PVOID BaseAddress,
    PVOID Buffer,
    ULONG NumberOfBytesToRead,
    PULONG NumberOfBytesRead
)
{
    BOOL ok = ReadProcessMemory(
        ProcessHandle,
        BaseAddress,
        Buffer,
        NumberOfBytesToRead,
        reinterpret_cast<SIZE_T*>(NumberOfBytesRead));
    return ok ? 0 : -1;
}

extern "C" intptr_t Driver_WriteVirtualMemory(
    HANDLE ProcessHandle,
    PVOID BaseAddress,
    PVOID Buffer,
    ULONG NumberOfBytesToWrite,
    PULONG NumberOfBytesWritten
)
{
    BOOL ok = WriteProcessMemory(
        ProcessHandle,
        BaseAddress,
        Buffer,
        NumberOfBytesToWrite,
        reinterpret_cast<SIZE_T*>(NumberOfBytesWritten));
    return ok ? 0 : -1;
}

std::uint32_t Driver_t::Find_Process(const std::string& Process_Name)
{
    HANDLE Snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (!Snapshot || Snapshot == INVALID_HANDLE_VALUE)
    {
        return 0;
    }

    PROCESSENTRY32 Process_Entry{};
    Process_Entry.dwSize = sizeof(PROCESSENTRY32);

    DWORD best_pid = 0;
    SIZE_T best_ws = 0;

    if (Process32First(Snapshot, &Process_Entry))
    {
        do
        {
            if (_stricmp(Process_Name.c_str(), Process_Entry.szExeFile) != 0)
                continue;
            const DWORD pid = Process_Entry.th32ProcessID;
            const SIZE_T ws = ProcessWorkingSet(pid);
            if (!best_pid || ws > best_ws)
            {
                best_pid = pid;
                best_ws = ws;
            }
        } while (Process32Next(Snapshot, &Process_Entry));
    }

    CloseHandle(Snapshot);
    if (best_pid)
        Process_ID = best_pid;
    return best_pid;
}

std::uint64_t Driver_t::Find_Module(const std::string& Module_Name)
{
    std::uint64_t Module_Address = 0;

    if (!Process_Handle)
    {
        return Module_Address;
    }

    auto peb_base = [&]() -> std::uint64_t {
        using Ntq = long(__stdcall*)(HANDLE, unsigned long, void*, unsigned long, unsigned long*);
        HMODULE ntdll = GetModuleHandleW(XSWL(L"ntdll.dll").c_str());
        if (!ntdll)
            return 0;
        auto ntq = reinterpret_cast<Ntq>(GetProcAddress(ntdll, XS("NtQueryInformationProcess").c_str()));
        if (!ntq)
            return 0;
        struct
        {
            void* r1;
            void* peb;
            void* r2[2];
            ULONG_PTR pid;
        } pbi{};
        unsigned long out = 0;
        if (ntq(Process_Handle, 0, &pbi, sizeof(pbi), &out) < 0 || !pbi.peb)
            return 0;
        std::uint64_t base = 0;
        SIZE_T n = 0;
        if (!ReadProcessMemory(Process_Handle, static_cast<char*>(pbi.peb) + 0x10, &base, sizeof(base), &n) || n != sizeof(base))
            return 0;
        return base;
    };

    DWORD Process_ID = GetProcessId(Process_Handle);
    HANDLE Snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, Process_ID);

    if (Snapshot == INVALID_HANDLE_VALUE)
    {
        Module_Address = peb_base();
        if (Module_Address)
            Base_Address = Module_Address;
        return Module_Address;
    }

    MODULEENTRY32 Module_Entry{};
    Module_Entry.dwSize = sizeof(MODULEENTRY32);

    if (Module32First(Snapshot, &Module_Entry))
    {
        do
        {
            if (!_stricmp(Module_Name.c_str(), Module_Entry.szModule))
            {
                Module_Address = reinterpret_cast<uint64_t>(Module_Entry.modBaseAddr);
                
                
                const char* name = Module_Entry.szModule;
                const std::size_t n = strlen(name);
                if (n >= 4 && _stricmp(name + (n - 4), XS(".exe").c_str()) == 0)
                    Base_Address = Module_Address;
                break;
            }
        } while (Module32Next(Snapshot, &Module_Entry));
    }

    CloseHandle(Snapshot);
    if (!Module_Address)
    {
        Module_Address = peb_base();
        if (Module_Address)
            Base_Address = Module_Address;
    }
    return Module_Address;
}

bool Driver_t::Attach_Process(const std::string& Process_Name)
{
    EnableSeDebug();
    const DWORD pid = Find_Process(Process_Name);
    if (!pid)
    {
        return false;
    }

    HANDLE Process = OpenRoblox(pid);
    if (!Process)
    {
        return false;
    }

    if (Process_Handle && Process_Handle != Process)
        CloseHandle(Process_Handle);
    Process_Handle = Process;
    Process_ID = pid;
    // CallGate / InstanceCreate use Jewsploit g_Memory — keep it on the same process.
    g_Memory.Attach(pid);
    return true;
}

std::string Driver_t::Read_String(std::uint64_t Address)
{
    if (!Process_Handle || Address < 0x10000)
        return XS("Unknown").c_str();

    const std::int32_t String_Length = Read<std::int32_t>(Address + 0x10);
    // Negative length used to size_t-wrap into a huge alloc and crash after idle soaks.
    if (String_Length <= 0 || String_Length > 255)
        return XS("Unknown").c_str();

    const std::uint64_t String_Address = (String_Length >= 16) ? Read<std::uint64_t>(Address) : Address;
    if (!String_Address || String_Address < 0x10000)
        return XS("Unknown").c_str();

    std::vector<char> Buffer(static_cast<std::size_t>(String_Length) + 1u, 0);
    ULONG got = 0;
    const intptr_t status = Driver_ReadVirtualMemory(Process_Handle, reinterpret_cast<void*>(String_Address),
        Buffer.data(), static_cast<ULONG>(Buffer.size()), &got);
    if (status != 0 || got == 0)
        return XS("Unknown").c_str();

    return std::string(Buffer.data(), static_cast<std::size_t>(String_Length));
}

void Driver_t::Write_String(std::uint64_t Address, const std::string& Value)
{
    if (!Process_Handle || Address < 0x10000)
        return;

    auto Str = Read<RbxString>(Address);
    const std::size_t Length = Value.length();
    // SSO buffer is always 15 usable chars; never invent a remote heap buffer (breaks Roblox GC).
    const bool currently_sso = Str.Length <= 15;
    std::size_t Capacity = static_cast<std::size_t>(Str.Capacity);
    if (currently_sso || Capacity <= 15)
        Capacity = 15;

    if (Capacity > (16 * 1024 * 1024))
        return;
    if (Length > Capacity)
        return;

    if (Length <= 15)
    {
        char Buf[16] = {};
        if (Length)
            std::memcpy(Buf, Value.data(), Length);
        Driver_WriteVirtualMemory(
            Process_Handle,
            reinterpret_cast<void*>(Address),
            Buf,
            16,
            nullptr);
        const std::uint64_t NewLength = Length;
        Driver_WriteVirtualMemory(Process_Handle, reinterpret_cast<void*>(Address + 0x10),
            (void*)&NewLength, sizeof(NewLength), nullptr);
        return;
    }

    if (currently_sso || !Str.Data.Pointer || Str.Data.Pointer < 0x10000)
        return;

    Driver_WriteVirtualMemory(
        Process_Handle,
        reinterpret_cast<void*>(Str.Data.Pointer),
        (void*)Value.data(),
        static_cast<ULONG>(Length),
        nullptr);
    if (Capacity > Length)
    {
        char Nul = 0;
        Driver_WriteVirtualMemory(
            Process_Handle,
            reinterpret_cast<void*>(Str.Data.Pointer + Length),
            &Nul,
            1,
            nullptr);
    }
    const std::uint64_t NewLength = Length;
    Driver_WriteVirtualMemory(
        Process_Handle,
        reinterpret_cast<void*>(Address + 0x10),
        (void*)&NewLength,
        sizeof(NewLength),
        nullptr);
}

std::uint32_t Driver_t::Get_Process()
{
    return Process_ID;
}

std::size_t Driver_t::ReadRaw(std::uint64_t Address, void* Buffer, std::size_t Size)
{
    SIZE_T Read = 0;
    Driver_ReadVirtualMemory(
        Process_Handle,
        reinterpret_cast<void*>(Address),
        Buffer,
        static_cast<ULONG>(Size),
        reinterpret_cast<PULONG>(&Read));
    return static_cast<std::size_t>(Read);
}

std::size_t Driver_t::WriteRaw(std::uint64_t Address, const void* Buffer, std::size_t Size)
{
    SIZE_T Written = 0;
    Driver_WriteVirtualMemory(
        Process_Handle,
        reinterpret_cast<void*>(Address),
        (void*)Buffer,
        static_cast<ULONG>(Size),
        reinterpret_cast<PULONG>(&Written));
    return static_cast<std::size_t>(Written);
}

std::uint64_t Driver_t::Alloc(std::size_t Size, DWORD Protection)
{
    return reinterpret_cast<std::uint64_t>(
        VirtualAllocEx(Process_Handle, nullptr, Size, MEM_RESERVE | MEM_COMMIT, Protection));
}

bool Driver_t::Free(std::uint64_t Address)
{
    return VirtualFreeEx(Process_Handle, reinterpret_cast<void*>(Address), 0, MEM_RELEASE) != 0;
}

std::uint64_t Driver_t::GetModuleBase(const std::string& Module_Name)
{
    return Find_Module(Module_Name);
}

std::uint64_t Driver_t::Get_Module()
{
    return Base_Address;
}

HANDLE Driver_t::Get_Handle()
{
    return Process_Handle;
}

#pragma optimize("", on)
