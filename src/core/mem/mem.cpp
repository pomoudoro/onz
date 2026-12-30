#include "core/mem/mem.hpp"

namespace onz {

std::optional<uintptr_t> IMemoryReader::read_pointer(uintptr_t address) const {
    const auto value = read<uint64_t>(address);
    if (!value) return std::nullopt;
    return static_cast<uintptr_t>(*value);
}

std::string IMemoryReader::read_cstring(uintptr_t address, size_t max_len) const {
    std::string out;
    if (max_len == 0) return out;
    out.reserve(max_len);
    char chunk[64];
    size_t offset = 0;
    while (offset < max_len) {
        const size_t want = (max_len - offset) < sizeof(chunk) ? (max_len - offset) : sizeof(chunk);
        if (!read_bytes(address + offset, chunk, want)) break;
        for (size_t i = 0; i < want; ++i) {
            const char c = chunk[i];
            if (c == '\0') return out;
            out.push_back(c);
        }
        offset += want;
    }
    return out;
}

bool UsermodeReader::read_bytes(uintptr_t address, void* out, size_t size) const {
    if (out == nullptr || size == 0 || size > kMaxReadSize || address < kMinAddress ||
        address > kMaxAddress || size > (kMaxAddress - address)) {
        reads_failed_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    SIZE_T got = 0;
    if (!ReadProcessMemory(process_, reinterpret_cast<LPCVOID>(address), out, size, &got) || got != size) {
        reads_failed_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    reads_ok_.fetch_add(1, std::memory_order_relaxed);
    bytes_read_.fetch_add(size, std::memory_order_relaxed);
    return true;
}

}  // namespace onz
