#include "mem/byovd.h"

#include <windows.h>
#include <psapi.h>

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

// GIGABYTE GIO (gdrv.sys) IOCTLs - CVE-2018-19320 / CVE-2018-19321.
constexpr DWORD kGioMemcpy    = 0xC3502808;
constexpr DWORD kGioMapPhys   = 0xC3502004;
constexpr DWORD kGioUnmapPhys = 0xC3502008;

#pragma pack(push, 1)
struct GioMemCpy {
    uint64_t dest;
    uint64_t src;
    uint32_t size;
};
struct GioPhysMap {
    uint32_t interfaceType;
    uint32_t bus;
    uint64_t physicalAddress;
    uint32_t ioSpace;
    uint32_t size;
};
#pragma pack(pop)
static_assert(sizeof(GioMemCpy) == 20, "GioMemCpy ABI mismatch");

constexpr uint64_t kPageSize = 0x1000;
constexpr uint64_t kPageMask = ~0xFFFULL;
constexpr size_t   kChunk    = 0x1000;     // bytes per GIO_memcpy request
constexpr size_t   kScanChunk = 0x10000;   // bytes per section scan read
constexpr size_t   kEprocessRead = 0x800;  // enough for EPROCESS names/links

inline bool IsKernelPointer(uint64_t value) {
    return value >= 0xFFFF800000000000ULL && value < 0xFFFFFFFFFFFFFFF0ULL;
}

bool FindBytes(const uint8_t* data, size_t size, const char* needle,
               size_t& offset) {
    const size_t n = std::strlen(needle);
    if (n == 0 || size < n)
        return false;
    const uint8_t* end = data + size;
    auto it = std::search(data, end, reinterpret_cast<const uint8_t*>(needle),
                          reinterpret_cast<const uint8_t*>(needle) + n);
    if (it == end)
        return false;
    offset = static_cast<size_t>(it - data);
    return true;
}

// ---------------------------------------------------------------------------
// Raw device wrapper
// ---------------------------------------------------------------------------
class GioDevice {
public:
    ~GioDevice() { Close(); }

    bool Open() {
        const wchar_t* names[] = {L"\\\\.\\GIO", L"\\\\.\\GIOV3"};
        for (const wchar_t* name : names) {
            HANDLE candidate = CreateFileW(name, GENERIC_READ | GENERIC_WRITE,
                                           FILE_SHARE_READ | FILE_SHARE_WRITE,
                                           nullptr, OPEN_EXISTING, 0, nullptr);
            if (candidate == INVALID_HANDLE_VALUE)
                continue;

            // Probe the ABI: copy a user address into a user buffer.
            uint64_t probe = 0;
            const uint64_t self = reinterpret_cast<uint64_t>(&probe);
            if (KernelReadOn(candidate, self, &probe, sizeof(probe)) &&
                probe == self) {
                device_ = candidate;
                return true;
            }
            CloseHandle(candidate);
        }
        return false;
    }

    void Close() {
        if (device_ && device_ != INVALID_HANDLE_VALUE)
            CloseHandle(device_);
        device_ = INVALID_HANDLE_VALUE;
    }

    bool Valid() const {
        return device_ && device_ != INVALID_HANDLE_VALUE;
    }

    bool KernelRead(uint64_t address, void* buffer, size_t size) const {
        return KernelReadOn(device_, address, buffer, size);
    }

    uint64_t MapPhysical(uint64_t physicalAddress, uint32_t size) const {
        GioPhysMap request{};
        request.physicalAddress = physicalAddress;
        request.size = size;

        uint64_t output[2]{};
        DWORD returned = 0;
        if (!DeviceIoControl(device_, kGioMapPhys, &request, sizeof(request),
                             output, sizeof(output), &returned, nullptr))
            return 0;
        return output[0];
    }

    void UnmapPhysical(uint64_t mappedAddress) const {
        uint64_t output[2]{};
        DWORD returned = 0;
        DeviceIoControl(device_, kGioUnmapPhys, &mappedAddress,
                        sizeof(mappedAddress), output, sizeof(output),
                        &returned, nullptr);
    }

private:
    static bool KernelReadOn(HANDLE device, uint64_t address, void* buffer,
                             size_t size) {
        auto* out = static_cast<uint8_t*>(buffer);
        while (size > 0) {
            const uint32_t chunk =
                static_cast<uint32_t>(std::min<size_t>(size, kChunk));

            GioMemCpy request{};
            request.dest = reinterpret_cast<uint64_t>(out);
            request.src  = address;
            request.size = chunk;

            DWORD returned = 0;
            if (!DeviceIoControl(device, kGioMemcpy, &request, sizeof(request),
                                 nullptr, 0, &returned, nullptr))
                return false;

            out += chunk;
            address += chunk;
            size -= chunk;
        }
        return true;
    }

    HANDLE device_ = INVALID_HANDLE_VALUE;
};

// ---------------------------------------------------------------------------
// Backend
// ---------------------------------------------------------------------------
class ByovdBackend final : public IMemoryBackend {
public:
    explicit ByovdBackend(uint32_t pid) : pid_(pid) {}

    bool Initialize() {
        if (!device_.Open())
            return false;

        physLimit_ = DetectPhysicalLimit();
        if (!physLimit_)
            return false;

        std::string exeName;
        if (!QueryBaseName(pid_, exeName) || exeName.empty())
            return false;

        if (!LocateDirectoryBase(exeName))
            return false;

        ready_ = true;
        return true;
    }

    bool Read(uint64_t address, void* buffer, size_t size) override {
        if (!ready_ || !address || !buffer || !size)
            return false;

        auto* out = static_cast<uint8_t*>(buffer);
        while (size > 0) {
            uint64_t physical = 0;
            if (!Translate(address, physical))
                return false;

            const uint64_t room = kPageSize - (address & 0xFFF);
            const size_t chunk = static_cast<size_t>(std::min<uint64_t>(size, room));
            if (!ReadPhysical(physical, out, chunk))
                return false;

            address += chunk;
            out += chunk;
            size -= chunk;
        }
        return true;
    }

    bool Write(uint64_t, const void*, size_t) override {
        // Read-only by design: the game memory is never modified.
        return false;
    }

    bool Valid() const override { return ready_; }
    const char* Name() const override { return "GIO BYOVD (gdrv.sys)"; }

private:
    // ---- physical memory primitives ---------------------------------------
    static uint64_t DetectPhysicalLimit() {
        ULONGLONG installedKb = 0;
        if (!GetPhysicallyInstalledSystemMemory(&installedKb) || !installedKb)
            return 0;
        // RAM can be remapped above the 4 GB MMIO hole.
        return installedKb * 1024ULL + 0x100000000ULL;
    }

    bool ReadPhysical(uint64_t physical, void* buffer, size_t size) {
        auto* out = static_cast<uint8_t*>(buffer);
        while (size > 0) {
            const uint64_t page = physical & kPageMask;
            const uint32_t offset = static_cast<uint32_t>(physical & 0xFFF);
            const size_t chunk =
                std::min<size_t>(size, static_cast<size_t>(kPageSize - offset));

            const uint64_t mapped = device_.MapPhysical(page, 0x1000);
            if (!mapped)
                return false;

            std::memcpy(out, reinterpret_cast<const void*>(
                                 static_cast<uintptr_t>(mapped + offset)),
                        chunk);
            device_.UnmapPhysical(mapped);

            physical += chunk;
            out += chunk;
            size -= chunk;
        }
        return true;
    }

    // ---- target process page tables ----------------------------------------
    bool Translate(uint64_t virtualAddress, uint64_t& physical) {
        if (!dtb_)
            return false;

        const uint64_t vpn = virtualAddress >> 12;
        auto cached = tlb_.find(vpn);
        if (cached != tlb_.end()) {
            physical = (cached->second << 12) | (virtualAddress & 0xFFF);
            return true;
        }

        uint64_t table = dtb_ & 0x000FFFFFFFFFF000ULL;
        const uint64_t indices[4] = {
            (virtualAddress >> 39) & 0x1FF,
            (virtualAddress >> 30) & 0x1FF,
            (virtualAddress >> 21) & 0x1FF,
            (virtualAddress >> 12) & 0x1FF,
        };

        uint64_t pageBase = 0;
        bool resolved = false;

        for (int level = 0; level < 4; ++level) {
            uint64_t entry = 0;
            if (!ReadPhysical(table + indices[level] * 8, &entry, 8))
                return false;
            if (!(entry & 1))
                return false;

            if (level == 1 && (entry & 0x80)) { // 1 GB page
                pageBase = (entry & 0x000FFFFFC0000000ULL) |
                           ((virtualAddress & 0x3FFFFFFFULL) & kPageMask);
                resolved = true;
                break;
            }
            if (level == 2 && (entry & 0x80)) { // 2 MB page
                pageBase = (entry & 0x000FFFFFFFE00000ULL) |
                           ((virtualAddress & 0x1FFFFFULL) & kPageMask);
                resolved = true;
                break;
            }

            const uint64_t next = entry & 0x000FFFFFFFFFF000ULL;
            if (level == 3) {
                pageBase = next;
                resolved = true;
                break;
            }
            if (!next)
                return false;
            table = next;
        }

        if (!resolved)
            return false;

        if (tlb_.size() >= 8192)
            tlb_.clear();
        tlb_[vpn] = pageBase >> 12;
        physical = pageBase | (virtualAddress & 0xFFF);
        return true;
    }

    // ---- bootstrap: find the target process's DirectoryTableBase ------------
    struct Section {
        uint64_t address;
        uint64_t size;
    };

    bool ValidateSystemEprocess(uint64_t candidate, uint64_t& linksOffset) {
        uint8_t buffer[kEprocessRead]{};
        if (!device_.KernelRead(candidate, buffer, sizeof(buffer)))
            return false;

        size_t nameOffset = 0;
        if (!FindBytes(buffer, sizeof(buffer), "System", nameOffset))
            return false;

        const uint64_t dtb = *reinterpret_cast<uint64_t*>(buffer + 0x28);
        if ((dtb & 0xFFF) != 0 || dtb < 0x100000 || dtb >= physLimit_)
            return false;

        // ActiveProcessLinks is a LIST_ENTRY whose Blink points back to the
        // list head inside this same EPROCESS. Finding that back-link gives
        // us the offset without hardcoding a Windows build layout.
        for (uint64_t off = 0x100; off + 16 <= kEprocessRead; off += 8) {
            const uint64_t flink = *reinterpret_cast<uint64_t*>(buffer + off);
            if (!IsKernelPointer(flink) || (flink & 7))
                continue;
            // Skip empty (self-linked) LIST_ENTRYs such as ThreadListHead.
            if (flink == candidate + off)
                continue;
            uint64_t blink = 0;
            if (!device_.KernelRead(flink + 8, &blink, sizeof(blink)))
                continue;
            if (blink != candidate + off)
                continue;
            // The next entry must look like another EPROCESS.
            uint64_t nextDtb = 0;
            if (!device_.KernelRead(flink - off + 0x28, &nextDtb, sizeof(nextDtb)))
                continue;
            if ((nextDtb & 0xFFF) != 0 || nextDtb < 0x100000 ||
                nextDtb >= physLimit_)
                continue;
            linksOffset = off;
            return true;
        }
        return false;
    }

    bool LocateDirectoryBase(const std::string& exeName) {
        uint64_t kernelBase = 0;
        if (!FindKernelModule(kernelBase))
            return false;

        uint8_t header[0x1000]{};
        if (!device_.KernelRead(kernelBase, header, sizeof(header)))
            return false;
        if (header[0] != 'M' || header[1] != 'Z')
            return false;

        const uint32_t peOffset = *reinterpret_cast<uint32_t*>(header + 0x3C);
        if (peOffset + 0x108 > sizeof(header) ||
            std::memcmp(header + peOffset, "PE\0\0", 4) != 0)
            return false;

        const uint16_t sectionCount =
            *reinterpret_cast<uint16_t*>(header + peOffset + 6);
        const uint16_t optionalSize =
            *reinterpret_cast<uint16_t*>(header + peOffset + 20);
        const size_t sectionTable = peOffset + 0x18 + optionalSize;

        std::vector<Section> sections;
        for (uint16_t i = 0; i < sectionCount; ++i) {
            const size_t off = sectionTable + static_cast<size_t>(i) * 40;
            if (off + 40 > sizeof(header))
                break;
            const uint32_t virtualSize =
                *reinterpret_cast<uint32_t*>(header + off + 8);
            const uint32_t virtualAddress =
                *reinterpret_cast<uint32_t*>(header + off + 12);
            const uint32_t characteristics =
                *reinterpret_cast<uint32_t*>(header + off + 36);
            if (!(characteristics & IMAGE_SCN_MEM_WRITE) || virtualSize == 0)
                continue;
            sections.push_back(
                {kernelBase + virtualAddress, std::min<uint32_t>(virtualSize, 0x4000000)});
        }
        if (sections.empty())
            return false;

        // 1) Find PsInitialSystemProcess by content: a writable-section
        //    pointer to the System EPROCESS.
        uint64_t systemProcess = 0;
        uint64_t linksOffset = 0;
        std::vector<uint8_t> chunk(kScanChunk);

        for (const Section& section : sections) {
            for (uint64_t offset = 0; offset < section.size && !systemProcess;
                 offset += kScanChunk) {
                const size_t want = static_cast<size_t>(
                    std::min<uint64_t>(kScanChunk, section.size - offset));
                if (!device_.KernelRead(section.address + offset, chunk.data(), want))
                    continue;
                for (size_t i = 0; i + 8 <= want; i += 8) {
                    const uint64_t candidate =
                        *reinterpret_cast<uint64_t*>(chunk.data() + i);
                    if (!IsKernelPointer(candidate))
                        continue;
                    if (ValidateSystemEprocess(candidate, linksOffset)) {
                        systemProcess = candidate;
                        break;
                    }
                }
            }
            if (systemProcess)
                break;
        }
        if (!systemProcess)
            return false;

        // 2) Walk ActiveProcessLinks until we hit the game's EPROCESS.
        const uint64_t head = systemProcess + linksOffset;
        uint64_t entry = 0;
        if (!device_.KernelRead(head, &entry, sizeof(entry)))
            return false;

        for (int guard = 0; guard < 4096; ++guard) {
            if (!IsKernelPointer(entry) || entry == head)
                break;

            const uint64_t eprocess = entry - linksOffset;
            uint8_t buffer[kEprocessRead]{};
            if (device_.KernelRead(eprocess, buffer, sizeof(buffer))) {
                size_t nameOffset = 0;
                if (FindBytes(buffer, sizeof(buffer), exeName.c_str(), nameOffset)) {
                    const uint64_t dtb =
                        *reinterpret_cast<uint64_t*>(buffer + 0x28);
                    if ((dtb & 0xFFF) == 0 && dtb >= 0x100000 &&
                        dtb < physLimit_) {
                        dtb_ = dtb;
                        return true;
                    }
                }
            }

            uint64_t next = 0;
            if (!device_.KernelRead(entry, &next, sizeof(next)))
                return false;
            entry = next;
        }
        return false;
    }

    static bool QueryBaseName(uint32_t pid, std::string& out) {
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process)
            return false;

        wchar_t path[MAX_PATH * 2]{};
        DWORD size = static_cast<DWORD>(std::size(path));
        const bool ok = QueryFullProcessImageNameW(process, 0, path, &size) != FALSE;
        CloseHandle(process);
        if (!ok || size == 0)
            return false;

        const wchar_t* base = path;
        for (const wchar_t* p = path; *p; ++p) {
            if (*p == L'\\')
                base = p + 1;
        }
        out.clear();
        for (const wchar_t* p = base; *p; ++p)
            out.push_back(static_cast<char>(*p)); // ASCII exe names (aces.exe)
        return true;
    }

    static bool FindKernelModule(uint64_t& base) {
        LPVOID drivers[2048]{};
        DWORD needed = 0;
        if (!EnumDeviceDrivers(drivers, sizeof(drivers), &needed))
            return false;

        const DWORD count = needed / sizeof(LPVOID);
        for (DWORD i = 0; i < count && i < 2048; ++i) {
            wchar_t name[MAX_PATH]{};
            if (!GetDeviceDriverBaseNameW(drivers[i], name, MAX_PATH))
                continue;
            if (_wcsnicmp(name, L"ntoskrnl", 8) == 0 ||
                _wcsnicmp(name, L"ntkrnl", 6) == 0) {
                base = reinterpret_cast<uint64_t>(drivers[i]);
                return base != 0;
            }
        }
        return false;
    }

    GioDevice device_;
    uint32_t  pid_ = 0;
    uint64_t  dtb_ = 0;
    uint64_t  physLimit_ = 0;
    bool      ready_ = false;
    std::unordered_map<uint64_t, uint64_t> tlb_;
};

} // namespace

std::unique_ptr<IMemoryBackend> CreateByovdBackend(uint32_t pid) {
    auto backend = std::make_unique<ByovdBackend>(pid);
    if (!backend->Initialize())
        return nullptr;
    return backend;
}
