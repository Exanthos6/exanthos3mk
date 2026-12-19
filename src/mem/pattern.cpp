#include "mem/pattern.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace {

std::string Trim(std::string s) {
    auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
    s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
    return s;
}

bool StartsWith(const std::string& s, const char* prefix) {
    return s.rfind(prefix, 0) == 0;
}

std::optional<uint64_t> ParseHex(const std::string& text) {
    std::string t = Trim(text);
    if (StartsWith(t, "+"))
        t.erase(0, 1);
    if (StartsWith(t, "0x") || StartsWith(t, "0X"))
        t.erase(0, 2);
    if (t.empty())
        return std::nullopt;
    uint64_t value = 0;
    for (char c : t) {
        int digit;
        if (c >= '0' && c <= '9')      digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return std::nullopt;
        value = (value << 4) | static_cast<uint64_t>(digit);
    }
    return value;
}

std::vector<std::string> SplitTopLevel(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string current;
    bool inQuotes = false;
    for (char c : s) {
        if (c == '"')
            inQuotes = !inQuotes;
        if (c == sep && !inQuotes) {
            out.push_back(Trim(current));
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    if (!Trim(current).empty())
        out.push_back(Trim(current));
    return out;
}

std::optional<uint64_t> LookupSymbol(
    const AddressContext& ctx, const std::string& name) {
    if (!ctx.symbols)
        return std::nullopt;
    for (const auto& [key, value] : *ctx.symbols) {
        if (key == name)
            return value;
    }
    return std::nullopt;
}

std::optional<uint64_t> ResolveSig(const std::string& expr,
                                   const AddressContext& ctx,
                                   std::string* error) {
    auto quote = expr.find('"');
    if (quote == std::string::npos) {
        if (error) *error = "missing quoted signature";
        return std::nullopt;
    }
    auto endQuote = expr.find('"', quote + 1);
    if (endQuote == std::string::npos) {
        if (error) *error = "unterminated signature string";
        return std::nullopt;
    }

    std::string sigText = expr.substr(quote + 1, endQuote - quote - 1);
    auto sig = ParseSignature(sigText);
    if (sig.empty()) {
        if (error) *error = "empty signature";
        return std::nullopt;
    }

    if (!ctx.mem || !ctx.moduleBase || !ctx.moduleSize) {
        if (error) *error = "no module context";
        return std::nullopt;
    }

    auto match = ScanSignature(*ctx.mem, ctx.moduleBase, ctx.moduleSize, sig);
    if (!match) {
        if (error) *error = "signature not found";
        return std::nullopt;
    }

    uint64_t address = *match;

    // Remaining tokens: optional "rip[:N]" then additive offsets.
    std::string rest = Trim(expr.substr(endQuote + 1));
    std::istringstream stream(rest);
    std::string token;
    auto hexToken = [&](std::string& t) -> bool {
        if (t != "+")
            return true;
        std::string next;
        if (!(stream >> next))
            return false;
        t = "+" + next;
        return true;
    };
    while (stream >> token) {
        if (token == "rip" || StartsWith(token, "rip:")) {
            int dispOffset = 3;
            if (token.size() > 4)
                dispOffset = std::atoi(token.c_str() + 4);
            int32_t disp = 0;
            if (!ctx.mem->Read(address + dispOffset, &disp, sizeof(disp))) {
                if (error) *error = "failed to read rip displacement";
                return std::nullopt;
            }
            address = address + dispOffset + 4 + static_cast<int64_t>(disp);
        } else {
            if (!hexToken(token)) {
                if (error) *error = "dangling '+' token";
                return std::nullopt;
            }
            auto add = ParseHex(token);
            if (!add) {
                if (error) *error = "bad offset token: " + token;
                return std::nullopt;
            }
            address += *add;
        }
    }
    return address;
}

} // namespace

std::vector<int> ParseSignature(const std::string& text) {
    std::vector<int> out;
    std::string token;
    std::istringstream stream(text);
    while (stream >> token) {
        if (token == "?" || token == "??" || token == "*") {
            out.push_back(-1);
            continue;
        }
        if (token.size() != 2)
            return {};
        int hi, lo;
        auto hex = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        hi = hex(token[0]);
        lo = hex(token[1]);
        if (hi < 0 || lo < 0)
            return {};
        out.push_back(hi * 16 + lo);
    }
    return out;
}

std::optional<uint64_t> ScanSignature(IMemoryBackend& mem, uint64_t start,
                                      size_t size, const std::vector<int>& sig) {
    if (sig.empty() || size < sig.size())
        return std::nullopt;

    constexpr size_t kChunk = 4 * 1024 * 1024;
    std::vector<uint8_t> buffer(kChunk + sig.size());

    for (size_t offset = 0; offset < size; offset += kChunk) {
        size_t want = std::min(kChunk + sig.size() - 1, size - offset);
        if (!mem.Read(start + offset, buffer.data(), want)) {
            // Page-wise fallback for partially unmapped regions.
            constexpr size_t kPage = 0x1000;
            for (size_t page = offset; page < offset + want; page += kPage) {
                size_t pageWant = std::min(kPage + sig.size() - 1, size - page);
                if (!mem.Read(start + page, buffer.data(), pageWant))
                    continue;
                for (size_t i = 0; i + sig.size() <= pageWant; ++i) {
                    bool hit = true;
                    for (size_t j = 0; j < sig.size(); ++j) {
                        if (sig[j] >= 0 && buffer[i + j] != static_cast<uint8_t>(sig[j])) {
                            hit = false;
                            break;
                        }
                    }
                    if (hit)
                        return start + page + i;
                }
            }
            continue;
        }

        for (size_t i = 0; i + sig.size() <= want; ++i) {
            bool hit = true;
            for (size_t j = 0; j < sig.size(); ++j) {
                if (sig[j] >= 0 && buffer[i + j] != static_cast<uint8_t>(sig[j])) {
                    hit = false;
                    break;
                }
            }
            if (hit)
                return start + offset + i;
        }
    }
    return std::nullopt;
}

std::optional<uint64_t> ResolveExpression(const std::string& rawExpr,
                                          const AddressContext& ctx,
                                          std::string* error) {
    std::string expr = Trim(rawExpr);
    if (expr.empty()) {
        if (error) *error = "empty expression";
        return std::nullopt;
    }

    if (StartsWith(expr, "sig:"))
        return ResolveSig(expr, ctx, error);

    if (StartsWith(expr, "[")) {
        auto close = expr.rfind(']');
        if (close == std::string::npos) {
            if (error) *error = "missing closing bracket";
            return std::nullopt;
        }
        std::string inner = expr.substr(1, close - 1);
        auto parts = SplitTopLevel(inner, ',');
        if (parts.empty()) {
            if (error) *error = "empty chain";
            return std::nullopt;
        }

        std::optional<uint64_t> current;
        const std::string& first = parts.front();
        if (StartsWith(first, "@")) {
            current = LookupSymbol(ctx, Trim(first.substr(1)));
        } else if (StartsWith(first, "sig:")) {
            current = ResolveSig(first, ctx, error);
        } else if (auto value = ParseHex(first)) {
            current = ctx.moduleBase + *value;
        }
        if (!current) {
            if (error && error->empty()) *error = "bad chain head: " + first;
            return std::nullopt;
        }

        for (size_t i = 1; i < parts.size(); ++i) {
            auto off = ParseHex(parts[i]);
            if (!off) {
                if (error) *error = "bad chain offset: " + parts[i];
                return std::nullopt;
            }
            uint64_t pointer = 0;
            if (!ctx.mem || !ctx.mem->ReadPtr(*current + *off, pointer) || !pointer) {
                if (error) *error = "failed to dereference chain at " + parts[i];
                return std::nullopt;
            }
            current = pointer;
        }
        return current;
    }

    if (StartsWith(expr, "@")) {
        auto value = LookupSymbol(ctx, Trim(expr.substr(1)));
        if (!value && error)
            *error = "unknown symbol: " + expr;
        return value;
    }

    auto value = ParseHex(expr);
    if (!value) {
        if (error) *error = "cannot parse: " + expr;
        return std::nullopt;
    }
    return ctx.moduleBase + *value;
}
