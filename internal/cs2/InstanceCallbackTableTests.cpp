#include "InstanceCallbackTable.hpp"
#include <cstring>
#include <iostream>
#include <stdexcept>
namespace {
struct Host { void** table; };
int Original(Host*, int value) { return value + 1; }
int Replacement(Host*, int value) { return value + 20; }
void Check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
}
int main() {
    try {
        const std::array<void*, 3> source{reinterpret_cast<void*>(0x1234),
            reinterpret_cast<void*>(&Original), reinterpret_cast<void*>(&Original)};
        const auto before = source;
        auto* original = const_cast<void**>(source.data() + 1);
        Host host{original};
        cs2::InstanceCallbackTable<2> observer;
        Check(observer.Install(&host, original, source, 1, reinterpret_cast<void*>(&Replacement)) == ERROR_SUCCESS,
              "Callback table installation failed");
        Check(std::memcmp(source.data(), before.data(), sizeof(source)) == 0, "Original callback table changed");
        Check(host.table != original && host.table[-1] == source[0], "RTTI locator was not preserved");
        using Fn = int (*)(Host*, int);
        Check(reinterpret_cast<Fn>(host.table[0])(&host, 2) == 3, "Unchanged entry was modified");
        Check(reinterpret_cast<Fn>(host.table[1])(&host, 2) == 22, "Replacement did not dispatch");
        Check(observer.Restore() && host.table == original, "Original table was not restored");
        Check(observer.Restore(), "Repeated restoration failed");
        Check(reinterpret_cast<Fn>(host.table[1])(&host, 2) == 3, "Restored callback was wrong");
        Host stale{nullptr}; cs2::InstanceCallbackTable<2> rejected;
        Check(rejected.Install(&stale, original, source, 0, reinterpret_cast<void*>(&Replacement)) == ERROR_INVALID_DATA &&
              stale.table == nullptr, "Stale instance table was overwritten");
        Check(rejected.Install(&host, original, source, 2, reinterpret_cast<void*>(&Replacement)) == ERROR_INVALID_PARAMETER,
              "Out-of-range callback slot was accepted");
        Host changed{original}; cs2::InstanceCallbackTable<2> second;
        Check(second.Install(&changed, original, source, 0, reinterpret_cast<void*>(&Replacement)) == ERROR_SUCCESS,
              "Second instance installation failed");
        void* other[2]{}; changed.table = other;
        Check(!second.Restore() && changed.table == other, "Another owner's table was overwritten during restoration");
        std::cout << "Instance callbacks preserve source and restore ownership\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
