#include "auth_policy.h"
bool LoginLimiter::take(const std::string &peer, int64_t now) {
    Bucket *selected = nullptr;
    for (auto &b : buckets)
        if (b.peer == peer && !b.peer.empty()) {
            selected = &b;
            break;
        }
    if (!selected) {
        for (auto &b : buckets)
            if (b.peer.empty() || now - b.since >= 60000) {
                selected = &b;
                break;
            }
        // A bounded table prevents memory growth. Eviction avoids globally
        // locking out legitimate clients; this is not a distributed DoS defense.
        if (!selected) {
            selected = &buckets[0];
            for (auto &b : buckets)
                if (b.since < selected->since)
                    selected = &b;
        }
        *selected = Bucket{peer, now, 0};
    }
    if (now - selected->since >= 60000 || now < selected->since) {
        selected->since = now;
        selected->attempts = 0;
    }
    if (selected->attempts >= 5)
        return false;
    selected->attempts++;
    return true;
}
void LoginLimiter::success(const std::string &peer) {
    for (auto &b : buckets)
        if (b.peer == peer)
            b = Bucket{};
}
