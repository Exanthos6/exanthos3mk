#include "mem/process.h"

#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>

#include <cwctype>
#include <vector>

namespace {

bool IEquals(const std::wstring& a, const std::wstring& b) {
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::towlower(a[i]) != std::towlower(b[i]))
            return false;
    }
    return true;
}

struct WindowSearch {
    DWORD pid = 0;
    HWND  best = nullptr;
    LONG  bestArea = 0;
};

BOOL CALLBACK EnumWindowsProc(HWND hwnd, LPARAM param) {
    auto* search = reinterpret_cast<WindowSearch*>(param);

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != search->pid)
        return TRUE;

    if (!IsWindowVisible(hwnd))
        return TRUE;
    if (GetWindow(hwnd, GW_OWNER) != nullptr)
        return TRUE;
    if (GetWindowTextLengthW(hwnd) == 0)
        return TRUE;

    RECT rect{};
    if (!GetClientRect(hwnd, &rect))
        return TRUE;

    LONG area = (rect.right - rect.left) * (rect.bottom - rect.top);
    if (area > search->bestArea) {
        search->bestArea = area;
        search->best = hwnd;
    }
    return TRUE;
}

} // namespace

bool FindProcess(const wchar_t* exeName, ProcessInfo& out) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return false;

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);

    bool found = false;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (IEquals(entry.szExeFile, exeName)) {
                out.pid  = entry.th32ProcessID;
                out.name = entry.szExeFile;
                found = true;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);

    if (!found)
        return false;

    return QueryMainModule(out.pid, out.base, out.size);
}

bool QueryMainModule(uint32_t pid, uint64_t& base, uint64_t& size) {
    HANDLE process = OpenProcess(
        PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!process)
        return false;

    HMODULE modules[1024]{};
    DWORD needed = 0;
    bool ok = false;

    if (EnumProcessModulesEx(process, modules, sizeof(modules), &needed,
                             LIST_MODULES_ALL)) {
        // Module 0 is the executable image.
        MODULEINFO info{};
        if (GetModuleInformation(process, modules[0], &info, sizeof(info))) {
            base = reinterpret_cast<uint64_t>(info.lpBaseOfDll);
            size = info.SizeOfImage;
            ok = true;
        }
    }

    CloseHandle(process);
    return ok;
}

uint64_t FindMainWindow(uint32_t pid) {
    WindowSearch search{};
    search.pid = pid;
    EnumWindows(EnumWindowsProc, reinterpret_cast<LPARAM>(&search));
    return reinterpret_cast<uint64_t>(search.best);
}
