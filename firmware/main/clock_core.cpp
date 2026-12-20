#include "clock_core.h"
#include <cstdlib>
#include <ctime>
void configure_prague_timezone() {
    setenv("TZ", "CET-1CEST,M3.5.0/2,M10.5.0/3", 1);
    tzset();
}
PragueClock prague_clock(int64_t utc_seconds, bool synchronized) {
    PragueClock result;
    if (!synchronized || utc_seconds < 1735689600)
        return result;
    const time_t utc = time_t(utc_seconds);
    tm local{};
    if (!localtime_r(&utc, &local))
        return result;
    char text[32];
    if (!strftime(text, sizeof(text), "%d.%m.%Y %H:%M:%S", &local))
        return result;
    result.valid = true;
    result.daylight_saving = local.tm_isdst > 0;
    result.utc_offset_s = result.daylight_saving ? 7200 : 3600;
    result.local_time = text;
    return result;
}
