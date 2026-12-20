#pragma once
#include <cstdint>

// All timestamps use monotonic milliseconds. The caller serializes access.
class WifiApPolicy {
    int64_t startup_until_ms = 0, stable_since_ms = -1, explicit_until_ms = 0;
    int64_t deadline() const;

public:
    static constexpr int64_t GRACE_MS = 15 * 60 * 1000;
    void started(int64_t now);
    void station_connected(int64_t now);
    void station_disconnected();
    void extend(int64_t now);
    bool explicit_hold_active(int64_t now) const;
    bool should_disable(int64_t now, bool clients_connected) const;
    int remaining_s(int64_t now, bool ap_active) const;
};
