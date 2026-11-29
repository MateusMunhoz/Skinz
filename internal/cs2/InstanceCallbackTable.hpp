#pragma once
#include <windows.h>
#include <array>
#include <cstddef>
#include <cstdint>

namespace cs2 {
// This storage and callback code must live until host exit: an in-flight call
// may still hold the copied table after Restore(). Source code/table stay intact.
template<std::size_t Slots> class InstanceCallbackTable {
    std::array<void*, Slots + 1> copy_{}; // MSVC RTTI locator at [-1].
    void* volatile* object_ = nullptr;
    void** original_ = nullptr;
public:
    InstanceCallbackTable() = default;
    InstanceCallbackTable(const InstanceCallbackTable&) = delete;
    InstanceCallbackTable& operator=(const InstanceCallbackTable&) = delete;
    DWORD Install(void* instance, void** expected, const std::array<void*, Slots + 1>& snapshot,
                  std::size_t slot, void* callback) noexcept {
        if (!instance || !expected || !callback || slot >= Slots ||
            reinterpret_cast<std::uintptr_t>(instance) % alignof(void*)) return ERROR_INVALID_PARAMETER;
        if (object_) return ERROR_ALREADY_INITIALIZED;
        copy_ = snapshot;
        copy_[slot + 1] = callback;
        auto* object = static_cast<void* volatile*>(instance);
        if (InterlockedCompareExchangePointer(object, copy_.data() + 1, expected) != expected)
            return ERROR_INVALID_DATA;
        original_ = expected;
        object_ = object;
        return ERROR_SUCCESS;
    }
    bool Restore() noexcept {
        if (!object_) return true;
        // Leave a table installed by another component intact.
        const auto observed = InterlockedCompareExchangePointer(object_, original_, copy_.data() + 1);
        return observed == copy_.data() + 1 || observed == original_;
    }
};
} // namespace cs2
