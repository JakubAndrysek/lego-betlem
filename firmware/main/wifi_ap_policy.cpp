#include "wifi_ap_policy.h"
#include <algorithm>

int64_t WifiApPolicy::deadline() const {
    const int64_t stable_until = stable_since_ms < 0 ? 0 : stable_since_ms + GRACE_MS;
    return std::max(std::max(startup_until_ms, stable_until), explicit_until_ms);
}
void WifiApPolicy::started(int64_t now) {
    startup_until_ms = now + GRACE_MS;
    stable_since_ms = -1;
}
void WifiApPolicy::station_connected(int64_t now) {
    if (stable_since_ms < 0)
        stable_since_ms = now;
}
void WifiApPolicy::station_disconnected() {
    stable_since_ms = -1;
}
void WifiApPolicy::extend(int64_t now) {
    explicit_until_ms = std::max(explicit_until_ms, now + GRACE_MS);
}
bool WifiApPolicy::explicit_hold_active(int64_t now) const {
    return now < explicit_until_ms;
}
bool WifiApPolicy::should_disable(int64_t now, bool clients_connected) const {
    return stable_since_ms >= 0 && !clients_connected && now >= deadline();
}
int WifiApPolicy::remaining_s(int64_t now, bool ap_active) const {
    return ap_active ? static_cast<int>((std::max<int64_t>(0, deadline() - now) + 999) / 1000) : 0;
}
