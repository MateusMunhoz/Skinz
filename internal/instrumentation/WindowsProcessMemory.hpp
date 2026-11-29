#pragma once

#include "ItemPropertyManager.hpp"

namespace instrumentation {

// Acessa somente o processo atual. Nao abre handles de outros processos.
class WindowsProcessMemory final : public IMemory {
public:
    // The engine phase stabilizes owned objects; cache mapping metadata only for
    // that one synchronous scan. SEH still guards every actual byte transfer.
    static void BeginScan() noexcept;
    static void EndScan() noexcept;
    static std::uint64_t PageQueries() noexcept;
    bool Readable(Address address, std::size_t bytes) const noexcept override;
    bool Writable(Address address, std::size_t bytes) const noexcept override;
    bool Read(Address source, void* destination, std::size_t bytes) const noexcept override;
    bool Write(Address destination, const void* source, std::size_t bytes) noexcept override;
private:
    static bool CheckPages(Address address, std::size_t bytes, bool write) noexcept;
};

} // namespace instrumentation
