#pragma once

#include "EngineBindings.hpp"
#include <memory>
#include <mutex>

namespace instrumentation {

// UI publishes copies; the host explicitly calls Update in its engine phase.
// Clear/Configure drain updates; UI publication/report reads never wait for an
// engine callback. Concurrent updates are rejected with Busy.
class InstrumentationSession final {
public:
    InstrumentationSession();
    ~InstrumentationSession();
    bool Configure(const ItemLayout& layout, IEngineBindings& engine, ProfileTable profiles);
    void Clear();
    bool TryClear(); // Render-thread teardown must never wait for engine work.
    bool PublishProfiles(ProfileTable profiles);
    ScanReport Update();
    ScanReport LastReport() const;

private:
    struct Configuration;
    std::mutex updateMutex_;
    mutable std::mutex configurationMutex_, reportMutex_;
    std::shared_ptr<Configuration> configuration_;
    ScanReport lastReport_;
};

} // namespace instrumentation
