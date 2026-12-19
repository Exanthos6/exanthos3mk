#include "mem/backend.h"
#include "mem/byovd.h"

#include <windows.h>
#include <winioctl.h>
#include "shared.h"

// ---------------------------------------------------------------------------
// ReadProcessMemory backend
// ---------------------------------------------------------------------------
class RpmBackend final : public IMemoryBackend {
public:
    explicit RpmBackend(uint32_t pid) {
        // PROCESS_VM_READ only; no VM_WRITE, no VM_OPERATION. BattlEye checks
        // handle rights during its periodic handle sweep, so keep this minimal.
        process_ = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION,
                               FALSE, pid);
    }

    ~RpmBackend() override {
        if (process_)
            CloseHandle(process_);
    }

    bool Read(uint64_t address, void* buffer, size_t size) override {
        if (!process_ || !address || !size)
            return false;
        SIZE_T read = 0;
        return ReadProcessMemory(process_, reinterpret_cast<LPCVOID>(address),
                                 buffer, size, &read) && read == size;
    }

    bool Write(uint64_t, const void*, size_t) override {
        // Deliberately unsupported: writing to the game is the #1 thing both
        // anti-cheats watch for. Everything here is read-only.
        return false;
    }

    bool Valid() const override { return process_ != nullptr; }
    const char* Name() const override { return "ReadProcessMemory"; }

private:
    HANDLE process_ = nullptr;
};

// ---------------------------------------------------------------------------
// Kernel driver backend
// ---------------------------------------------------------------------------
class DriverBackend final : public IMemoryBackend {
public:
    explicit DriverBackend(uint32_t pid) : pid_(pid) {
        device_ = CreateFileW(WTCORE_USER_PATH, GENERIC_READ | GENERIC_WRITE,
                              0, nullptr, OPEN_EXISTING, 0, nullptr);
    }

    ~DriverBackend() override {
        if (device_ && device_ != INVALID_HANDLE_VALUE)
            CloseHandle(device_);
    }

    bool Read(uint64_t address, void* buffer, size_t size) override {
        if (!Valid() || !address || !size || size > 0x1000000)
            return false;

        WTCORE_READ_REQ req{};
        req.ProcessId = pid_;
        req.Address   = address;
        req.Size      = static_cast<unsigned int>(size);

        DWORD returned = 0;
        return DeviceIoControl(device_, IOCTL_WTCORE_READ,
                               &req, sizeof(req),
                               buffer, static_cast<DWORD>(size),
                               &returned, nullptr) && returned == size;
    }

    bool Write(uint64_t, const void*, size_t) override { return false; }

    bool Valid() const override {
        return device_ && device_ != INVALID_HANDLE_VALUE;
    }

    const char* Name() const override { return "WTCore driver"; }

private:
    HANDLE   device_ = INVALID_HANDLE_VALUE;
    uint32_t pid_    = 0;
};

std::unique_ptr<IMemoryBackend> CreateBackend(uint32_t pid) {
    // Preferred: signed vulnerable driver via BYOVD (nothing to sign/install
    // beyond the vendor's own driver).
    if (auto byovd = CreateByovdBackend(pid))
        return byovd;

    // Next: custom WTCore driver (no process handle, needs test signing).
    auto driver = std::make_unique<DriverBackend>(pid);
    if (driver->Valid())
        return driver;

    // Fallback: ReadProcessMemory.
    return std::make_unique<RpmBackend>(pid);
}
