#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>

namespace onz {

// Interface de leitura; o v0.1 so tem a implementacao usermode (RPM).
class IMemoryReader {
public:
    virtual ~IMemoryReader() = default;

    virtual bool read_bytes(uintptr_t address, void* out, size_t size) const = 0;

    template <typename T>
    std::optional<T> read(uintptr_t address) const {
        T value{};
        if (!read_bytes(address, &value, sizeof(T))) return std::nullopt;
        return value;
    }

    template <typename T>
    bool read_into(uintptr_t address, T& out) const {
        return read_bytes(address, &out, sizeof(T));
    }

    std::optional<uintptr_t> read_pointer(uintptr_t address) const;
    std::string read_cstring(uintptr_t address, size_t max_len) const;
};

// Leitura externa via ReadProcessMemory, com bounds check e estatisticas.
class UsermodeReader final : public IMemoryReader {
public:
    explicit UsermodeReader(HANDLE process) : process_(process) {}

    bool read_bytes(uintptr_t address, void* out, size_t size) const override;

    uint64_t reads_ok() const { return reads_ok_.load(std::memory_order_relaxed); }
    uint64_t reads_failed() const { return reads_failed_.load(std::memory_order_relaxed); }
    uint64_t bytes_read() const { return bytes_read_.load(std::memory_order_relaxed); }

    // Limites do espaco de usuario x64 aceitos pelo bounds check.
    static constexpr uintptr_t kMinAddress = 0x10000;
    static constexpr uintptr_t kMaxAddress = 0x00007FFFFFFEFFFFULL;
    static constexpr size_t kMaxReadSize = 1 << 20;

private:
    HANDLE process_ = nullptr;
    mutable std::atomic<uint64_t> reads_ok_{0};
    mutable std::atomic<uint64_t> reads_failed_{0};
    mutable std::atomic<uint64_t> bytes_read_{0};
};

}  // namespace onz
