#pragma once
#include "GloveCatalog.hpp"
#include "AgentChanger.hpp"
#include <memory>

namespace cs2 {
struct WearableSettings {
    GloveProfile gloves;      // preset CT
    GloveProfile glovesT;     // preset T
    AgentProfile terrorists, counterTerrorists;
    std::uint16_t sky = 0;    // SkyCatalog id; 0 = ceu original do mapa
};
// UI publishes an immutable snapshot; the engine callback never waits on the UI.
inline std::shared_ptr<const WearableSettings> wearableSettings = std::make_shared<const WearableSettings>();
inline std::shared_ptr<const WearableSettings> GetWearableSettings() noexcept {
    return std::atomic_load_explicit(&wearableSettings, std::memory_order_acquire);
}
inline void PublishWearableSettings(WearableSettings settings) {
    std::atomic_store_explicit(&wearableSettings, std::make_shared<const WearableSettings>(settings), std::memory_order_release);
}
} // namespace cs2
