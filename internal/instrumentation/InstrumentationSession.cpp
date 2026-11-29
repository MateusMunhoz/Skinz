#include "InstrumentationSession.hpp"
#include "WindowsProcessMemory.hpp"
#include "../CS2EngineAccess.hpp"
#include <utility>

namespace instrumentation {

struct InstrumentationSession::Configuration {
    WindowsProcessMemory memory;
    CS2EngineAccess access;
    ItemPropertyManager manager;

    Configuration(const ItemLayout& layout, IEngineBindings& engine)
        : access(memory, engine, layout.localPlayerPointerSlot, layout.pawnSize),
          manager(layout, memory, access) {}
};

InstrumentationSession::InstrumentationSession() {
    lastReport_.status = ScanStatus::EngineUnavailable;
}
InstrumentationSession::~InstrumentationSession() = default;

bool InstrumentationSession::Configure(const ItemLayout& layout, IEngineBindings& engine,
                                       ProfileTable profiles) {
    if (!layout.Valid()) return false;
    auto candidate = std::make_shared<Configuration>(layout, engine);
    if (!candidate->manager.ReplaceProfiles(std::move(profiles))) return false;
    std::lock_guard<std::mutex> updateLock(updateMutex_);
    std::lock_guard<std::mutex> configurationLock(configurationMutex_);
    std::lock_guard<std::mutex> reportLock(reportMutex_);
    configuration_ = std::move(candidate);
    lastReport_ = {};
    lastReport_.status = ScanStatus::EngineUnavailable;
    return true;
}

void InstrumentationSession::Clear() {
    std::lock_guard<std::mutex> updateLock(updateMutex_);
    std::lock_guard<std::mutex> configurationLock(configurationMutex_);
    std::lock_guard<std::mutex> reportLock(reportMutex_);
    configuration_.reset();
    lastReport_ = {};
    lastReport_.status = ScanStatus::EngineUnavailable;
}

bool InstrumentationSession::TryClear() {
    std::unique_lock<std::mutex> updateLock(updateMutex_, std::try_to_lock);
    if (!updateLock.owns_lock()) return false;
    std::lock_guard<std::mutex> configurationLock(configurationMutex_);
    std::lock_guard<std::mutex> reportLock(reportMutex_);
    configuration_.reset();
    lastReport_ = {};
    lastReport_.status = ScanStatus::EngineUnavailable;
    return true;
}

bool InstrumentationSession::PublishProfiles(ProfileTable profiles) {
    std::shared_ptr<Configuration> configuration;
    {
        std::lock_guard<std::mutex> lock(configurationMutex_);
        configuration = configuration_;
    }
    return configuration && configuration->manager.ReplaceProfiles(std::move(profiles));
}

ScanReport InstrumentationSession::Update() {
    std::unique_lock<std::mutex> lock(updateMutex_, std::try_to_lock);
    if (!lock.owns_lock()) {
        ScanReport busy;
        busy.status = ScanStatus::Busy;
        return busy;
    }
    std::shared_ptr<Configuration> configuration;
    {
        std::lock_guard<std::mutex> configurationLock(configurationMutex_);
        configuration = configuration_;
    }
    ScanReport report;
    report.status = ScanStatus::EngineUnavailable;
    if (configuration) report = configuration->manager.Update();
    {
        std::lock_guard<std::mutex> reportLock(reportMutex_);
        lastReport_ = report;
    }
    return report;
}

ScanReport InstrumentationSession::LastReport() const {
    std::lock_guard<std::mutex> lock(reportMutex_);
    return lastReport_;
}

} // namespace instrumentation
