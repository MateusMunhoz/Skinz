#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

#include "WindowsProcessMemory.hpp"
#include <cstring>

namespace instrumentation {
namespace {
// Paginas ja validadas (residentes e com protecao legivel/gravavel) durante a varredura em
// curso: os mesmos poucos milhares de bytes (lista de entidades, armas, client.dll) sao lidos
// centenas de vezes por varredura, e cada validacao e uma chamada de sistema
// (QueryWorkingSetEx). So vale dentro de uma varredura (BeginScan..EndScan) e so guarda
// sucessos; a copia continua sob SEH, que cobre uma pagina liberada no meio do caminho.
struct PageHit { Address page = 0; bool writable = false; };
constexpr std::size_t PageHitSlots = 128;
struct PageCache {
    bool active = false;
    unsigned used = 0, last = 0, next = 0;
    std::array<MEMORY_BASIC_INFORMATION, 64> regions{};
    std::array<PageHit, PageHitSlots> hits{};
    std::uint64_t queries = 0;
};
thread_local PageCache pageCache;
bool QueryPage(Address address, MEMORY_BASIC_INFORMATION& result) noexcept {
    const auto contains = [address](const MEMORY_BASIC_INFORMATION& region) noexcept {
        const auto base = reinterpret_cast<Address>(region.BaseAddress);
        return address >= base && address - base < region.RegionSize;
    };
    if (pageCache.active && pageCache.used) {
        // Item fields and RTTI walks commonly access one region repeatedly.
        // Check that region directly before searching the bounded working set.
        if (contains(pageCache.regions[pageCache.last])) {
            result = pageCache.regions[pageCache.last]; return true;
        }
        for (unsigned i = 0; i < pageCache.used; ++i) {
            if (i == pageCache.last || !contains(pageCache.regions[i])) continue;
            pageCache.last = i; result = pageCache.regions[i]; return true;
        }
    }
    ++pageCache.queries;
    if (VirtualQuery(reinterpret_cast<const void*>(address), &result, sizeof(result)) != sizeof(result)) return false;
    if (pageCache.active && result.State == MEM_COMMIT && !(result.Protect & (PAGE_GUARD | PAGE_NOACCESS))) {
        // A full cache must keep learning: otherwise all regions first visited
        // after capacity incur VirtualQuery on every field for the whole scan.
        const auto slot = pageCache.used < pageCache.regions.size() ? pageCache.used++ : pageCache.next;
        pageCache.regions[slot] = result;
        pageCache.last = slot;
        pageCache.next = (slot + 1) % pageCache.regions.size();
    }
    return true;
}

bool ProtectionAllows(DWORD protect, bool write) noexcept {
    if (protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    const DWORD protection = protect & 0xFFu;
    const bool readable = protection == PAGE_READONLY || protection == PAGE_READWRITE ||
        protection == PAGE_WRITECOPY || protection == PAGE_EXECUTE_READ ||
        protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
    const bool writable = protection == PAGE_READWRITE || protection == PAGE_WRITECOPY ||
        protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;
    return readable && (!write || writable);
}

// VirtualQuery percorre a tabela de paginas ate o fim da regiao para calcular
// RegionSize: ~18 ms numa regiao de 2 GB, tamanho comum dos heaps do CS2.
// QueryWorkingSetEx consulta so as paginas pedidas (<1 us). Paginas residentes
// com protecao legivel sao aceitas aqui; qualquer outra (fora do working set,
// guard, noaccess, livre) segue para a validacao completa por VirtualQuery.
constexpr Address PageSize = 4096;
bool ResidentPagesAllow(Address first, Address last, bool write, Address& slowPage) noexcept {
    std::array<PSAPI_WORKING_SET_EX_INFORMATION, 8> batch{};
    for (Address page = first;;) {
        std::size_t count = 0;
        for (Address cursor = page; count < batch.size(); cursor += PageSize) {
            batch[count++].VirtualAddress = reinterpret_cast<void*>(cursor);
            if (cursor == last) break;
        }
        if (!QueryWorkingSetEx(GetCurrentProcess(), batch.data(), static_cast<DWORD>(count * sizeof(batch[0])))) {
            slowPage = page; return false;
        }
        for (std::size_t i = 0; i < count; ++i) {
            const auto& attributes = batch[i].VirtualAttributes;

            if (!attributes.Valid || !ProtectionAllows(static_cast<DWORD>(attributes.Win32Protection), write)) {
                slowPage = reinterpret_cast<Address>(batch[i].VirtualAddress); return false;
            }
        }
        const auto end = reinterpret_cast<Address>(batch[count - 1].VirtualAddress);
        if (end == last) return true;
        page = end + PageSize;
    }
}
}
void WindowsProcessMemory::BeginScan() noexcept {
    pageCache.active = true; pageCache.used = 0; pageCache.last = 0; pageCache.next = 0; pageCache.queries = 0;
    pageCache.hits.fill({});
}
void WindowsProcessMemory::EndScan() noexcept { pageCache.active = false; pageCache.used = 0; pageCache.hits.fill({}); }
std::uint64_t WindowsProcessMemory::PageQueries() noexcept { return pageCache.queries; }

// VirtualQuery informa protecao/mapeamento; nao comprova identidade ou vida
// util de objetos C++. Estas ultimas pertencem ao contrato de IEntityAccess.
// https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-virtualquery
// https://learn.microsoft.com/en-us/windows/win32/memory/memory-protection-constants
bool WindowsProcessMemory::CheckPages(Address address, std::size_t bytes, bool write) noexcept {
    if (!address || !bytes || bytes - 1 > std::numeric_limits<Address>::max() - address)
        return false;
    const Address first = address & ~(PageSize - 1), last = (address + bytes - 1) & ~(PageSize - 1);
    // Intervalos longos nao entram no cache (a busca seria mais cara que a consulta).
    const bool cacheable = pageCache.active && (last - first) / PageSize < PageHitSlots;
    if (cacheable) {
        bool all = true;
        for (Address page = first;; page += PageSize) {
            const auto& hit = pageCache.hits[(page / PageSize) % PageHitSlots];
            if (hit.page != page || (write && !hit.writable)) { all = false; break; }
            if (page == last) break;
        }
        if (all) return true;
    }
    const auto remember = [&]() noexcept {
        if (!cacheable) return;
        for (Address page = first;; page += PageSize) {
            auto& hit = pageCache.hits[(page / PageSize) % PageHitSlots];
            hit.writable = (hit.page == page && hit.writable) || write;
            hit.page = page;
            if (page == last) break;
        }
    };
    Address slowPage = first;
    if (ResidentPagesAllow(first, last, write, slowPage)) { remember(); return true; }
    // Paginas anteriores a slowPage ja foram aceitas; valida o restante pelo caminho completo.
    auto cursor = slowPage > address ? slowPage : address;
    auto remaining = bytes - (cursor - address);
    while (remaining) {
        MEMORY_BASIC_INFORMATION info{};
        if (!QueryPage(cursor, info) ||
            info.State != MEM_COMMIT || !ProtectionAllows(info.Protect, write))
            return false;
        const Address region = reinterpret_cast<Address>(info.BaseAddress);
        if (cursor < region || cursor - region >= info.RegionSize) return false;
        const auto available = info.RegionSize - (cursor - region);
        const auto step = remaining < available ? remaining : available;
        remaining -= step;
        if (!remaining) { remember(); return true; }
        if (step > std::numeric_limits<Address>::max() - cursor) return false;
        cursor += step;
    }
    return true;
}

bool WindowsProcessMemory::Readable(Address address, std::size_t bytes) const noexcept {
    return CheckPages(address, bytes, false);
}

bool WindowsProcessMemory::Writable(Address address, std::size_t bytes) const noexcept {
    return CheckPages(address, bytes, true);
}

bool WindowsProcessMemory::Read(Address source, void* destination, std::size_t bytes) const noexcept {
    if (!destination || !Readable(source, bytes)) return false;
    // This is an internal adapter: no cross-process kernel copy is needed.
    // Page validation preserves guard/noaccess semantics; SEH covers a mapping
    // change after validation. A failed transfer can still have been partial.
    __try { std::memcpy(destination, reinterpret_cast<const void*>(source), bytes); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

bool WindowsProcessMemory::Write(Address destination, const void* source, std::size_t bytes) noexcept {
    if (!source || !Writable(destination, bytes)) return false;
    __try { std::memcpy(reinterpret_cast<void*>(destination), source, bytes); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

} // namespace instrumentation
