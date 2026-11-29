#include "BoundedCache.hpp"
#include <iostream>
#include <memory>

namespace {
int failures = 0;
void Check(bool condition, const char* message) {
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}

void CapacityIsBounded() {
    ui::BoundedCache<int, int> cache(4);
    for (int i = 0; i < 100; ++i) {
        if (i % 3 == 0) cache.BeginPaint();
        cache.Insert(i, i);
    }
    Check(cache.Size() <= cache.Capacity(), "size stays within capacity");
    Check(cache.Find(99) != nullptr, "the entry just inserted is present");
}

void NullValuesAreCached() {
    // Miniatura ausente e guardada como unique_ptr nulo e nao deve ser
    // confundida com "nao esta no cache".
    ui::BoundedCache<int, std::unique_ptr<int>> cache(2);
    cache.Insert(7, nullptr);
    const auto* found = cache.Find(7);
    Check(found != nullptr && !*found, "a null value is a cache hit");
}

void VisibleEntriesSurvive() {
    // Pintura anterior deixou 0..3 no cache; a pintura atual usa 0 e 1 (ainda
    // na tela) e insere uma nova entrada. A remocao deve sair de 2 ou 3.
    ui::BoundedCache<int, int> cache(4);
    cache.BeginPaint();
    for (int i = 0; i < 4; ++i) cache.Insert(i, i);
    cache.BeginPaint();
    cache.Find(0); cache.Find(1);
    cache.Insert(10, 10);
    Check(cache.Find(0) && cache.Find(1), "entries drawn in this paint are not evicted");
    Check(cache.Find(10) != nullptr, "new entry inserted");
    Check(cache.Size() == 4, "exactly one entry evicted");
}

void ClearEmpties() {
    ui::BoundedCache<int, int> cache(3);
    cache.Insert(1, 1); cache.Insert(2, 2);
    cache.Clear();
    Check(cache.Size() == 0 && !cache.Find(1), "Clear removes everything");
}
} // namespace

int main() {
    CapacityIsBounded();
    NullValuesAreCached();
    VisibleEntriesSurvive();
    ClearEmpties();
    if (failures) { std::cerr << failures << " failure(s)\n"; return 1; }
    std::cout << "bounded cache tests passed\n";
    return 0;
}
