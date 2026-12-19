#pragma once

#include <cstdint>
#include <string>

struct ProcessInfo {
    uint32_t pid = 0;
    uint64_t base = 0;
    uint64_t size = 0;
    std::wstring name;
};

// Finds the first process whose executable name matches (case-insensitive).
bool FindProcess(const wchar_t* exeName, ProcessInfo& out);

// Main module base/size for an already opened PID.
bool QueryMainModule(uint32_t pid, uint64_t& base, uint64_t& size);

// Finds the top-level visible window owned by the process.
uint64_t FindMainWindow(uint32_t pid);
