#pragma once

#include <cstdint>
#include <cstddef>
#include <memory>
#include <string>
#include <type_traits>

// Abstraction over the way memory is read out of the game.
//   RpmBackend    - ReadProcessMemory (works out of the box, more detectable)
//   DriverBackend - custom kernel driver via IOCTL (no process handle, preferred)
class IMemoryBackend {
public:
    virtual ~IMemoryBackend() = default;

    virtual bool Read(uint64_t address, void* buffer, size_t size) = 0;
    virtual bool Write(uint64_t address, const void* buffer, size_t size) = 0;
    virtual bool Valid() const = 0;
    virtual const char* Name() const = 0;

    template <typename T>
    bool ReadT(uint64_t address, T& out) {
        static_assert(std::is_trivially_copyable_v<T>);
        return Read(address, &out, sizeof(T));
    }

    template <typename T>
    T ReadValue(uint64_t address, T fallback = T{}) {
        static_assert(std::is_trivially_copyable_v<T>);
        T v{};
        return Read(address, &v, sizeof(T)) ? v : fallback;
    }

    bool ReadPtr(uint64_t address, uint64_t& out) { return ReadT<uint64_t>(address, out); }
};

// Tries the driver first, falls back to ReadProcessMemory.
std::unique_ptr<IMemoryBackend> CreateBackend(uint32_t pid);
