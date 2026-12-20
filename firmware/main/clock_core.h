#pragma once
#include <cstdint>
#include <string>
// POSIX timezone rules for Europe/Prague, including CET/CEST transitions.
void configure_prague_timezone();
struct PragueClock {
    bool valid = false, daylight_saving = false;
    int utc_offset_s = 0;
    std::string local_time;
};
PragueClock prague_clock(int64_t utc_seconds, bool synchronized);
