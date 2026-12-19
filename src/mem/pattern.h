#pragma once

#include "mem/backend.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// IDA-style signature: "48 8B 05 ? ? ? ? 48 85 C0"
// Wildcards may be written as '?', '??' or '*'.
std::vector<int> ParseSignature(const std::string& text);

// Scans [start, start+size) in chunks, returns the first match address.
std::optional<uint64_t> ScanSignature(IMemoryBackend& mem, uint64_t start,
                                      size_t size, const std::vector<int>& sig);

// Resolves an address expression, e.g.
//   0x1234
//   [0x1234, 0x10, 0x20]
//   sig:"48 8B 05 ? ? ? ?" rip + 0x10
//   [@local_player, 0x8]
struct AddressContext {
    IMemoryBackend* mem = nullptr;
    uint64_t moduleBase = 0;
    size_t   moduleSize = 0;
    // Previously resolved symbols, filled as the config is parsed in order.
    const std::vector<std::pair<std::string, uint64_t>>* symbols = nullptr;
};

std::optional<uint64_t> ResolveExpression(const std::string& expr,
                                          const AddressContext& ctx,
                                          std::string* error = nullptr);
