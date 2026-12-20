#include "wifi_ap_policy.h"
#include <cassert>

int main() {
    constexpr int64_t minute = 60 * 1000;
    WifiApPolicy policy;
    policy.started(0);
    policy.station_connected(0);
    assert(!policy.should_disable(30000, false)); // The former 30-second cutoff.
    assert(!policy.should_disable(15 * minute - 1, false));
    assert(policy.remaining_s(15 * minute - 1, true) == 1);
    assert(policy.should_disable(15 * minute, false));
    assert(policy.remaining_s(0, false) == 0);
    assert(!policy.should_disable(20 * minute, true));
    assert(policy.remaining_s(20 * minute, true) == 0); // Client alone holds AP open.
    assert(policy.should_disable(20 * minute, false));

    policy = WifiApPolicy{};
    policy.started(0);
    policy.station_connected(0);
    policy.extend(14 * minute); // BOOT and successful Wi-Fi/AP submissions share this.
    assert(policy.explicit_hold_active(28 * minute));
    assert(!policy.should_disable(28 * minute, false));
    assert(policy.remaining_s(28 * minute, true) == 60);
    policy.extend(28 * minute); // Saving unchanged fields also extends the hold.
    assert(!policy.should_disable(42 * minute, false));
    assert(policy.should_disable(43 * minute, false));
    assert(!policy.explicit_hold_active(43 * minute));

    policy.station_disconnected();
    assert(!policy.should_disable(90 * minute, false)); // Failed station leaves fallback AP.
    policy.station_connected(90 * minute);
    assert(!policy.should_disable(104 * minute, false));
    assert(policy.should_disable(105 * minute, false));

    policy.started(110 * minute);                        // Reconfiguration restarts the startup grace.
    assert(!policy.should_disable(110 * minute, false)); // No successful station connection.
    policy.station_connected(111 * minute);
    policy.station_connected(112 * minute); // Renewing an IP does not restart stable grace.
    assert(policy.should_disable(126 * minute, false));

    WifiApPolicy fallback;
    fallback.started(0);
    assert(!fallback.should_disable(200 * minute, false));
    assert(fallback.remaining_s(200 * minute, true) == 0);

    WifiApPolicy explicit_before_start;
    explicit_before_start.extend(0);
    explicit_before_start.started(minute);
    explicit_before_start.station_connected(2 * minute);
    assert(explicit_before_start.remaining_s(14 * minute, true) == 3 * 60);
    assert(!explicit_before_start.should_disable(16 * minute, false));
    assert(explicit_before_start.should_disable(17 * minute, false));
}
