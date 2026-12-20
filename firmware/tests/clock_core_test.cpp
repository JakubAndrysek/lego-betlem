#include "clock_core.h"
#include <cassert>
int main() {
    configure_prague_timezone();
    assert(!prague_clock(0, false).valid);
    assert(!prague_clock(1784116800, false).valid); // A plausible date alone is not a sync.
    auto winter = prague_clock(1768478400, true);
    assert(winter.valid && !winter.daylight_saving && winter.local_time == "15.01.2026 13:00:00"
           && winter.utc_offset_s == 3600);
    auto summer = prague_clock(1784116800, true);
    assert(summer.valid && summer.daylight_saving && summer.local_time == "15.07.2026 14:00:00"
           && summer.utc_offset_s == 7200);
    assert(prague_clock(1774745999, true).local_time == "29.03.2026 01:59:59");
    assert(prague_clock(1774746000, true).local_time == "29.03.2026 03:00:00");
    assert(prague_clock(1792889999, true).local_time == "25.10.2026 02:59:59");
    auto fallback = prague_clock(1792890000, true);
    assert(fallback.local_time == "25.10.2026 02:00:00" && !fallback.daylight_saving);
    assert(prague_clock(1784116800, true).valid); // Keeps time after a Wi-Fi disconnect.
}
