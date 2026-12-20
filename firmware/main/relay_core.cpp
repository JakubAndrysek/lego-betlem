#include "relay_core.h"
#include <algorithm>
#include <ctime>

namespace {
bool valid_durations(int maximum, int demo, int manual, int donation) {
    return maximum >= 1 && maximum <= 3600 && demo >= 1 && demo <= maximum && manual >= 1 && manual <= maximum
           && donation >= 1 && donation <= maximum;
}
}
RelayClock relay_clock(int64_t epoch_s, bool synchronized) {
    RelayClock result;
    if (!synchronized || epoch_s < 1735689600)
        return result;
    const time_t stamp = time_t(epoch_s);
    tm local{};
    if (!localtime_r(&stamp, &local))
        return result;
    result.valid = true;
    result.epoch_s = epoch_s;
    // Civil hour identifies the repeated autumn hour once, independent of DST offset.
    result.hour_id = (int64_t(local.tm_year) * 366 + local.tm_yday) * 24 + local.tm_hour;
    result.minute_of_day = local.tm_hour * 60 + local.tm_min;
    result.second = local.tm_sec;
    return result;
}
bool valid_relay_config(const RelayConfig &c) {
    return c.version == 2 && c.demo_minute >= 0 && c.demo_minute <= 59 && c.operating_start_minute >= 0
           && c.operating_start_minute < 1440 && c.operating_end_minute >= 0 && c.operating_end_minute < 1440
           && valid_durations(c.max_run_s, c.demo_duration_s, c.manual_duration_s, c.donation_duration_s);
}
bool valid_legacy_relay_config(const LegacyRelayConfig &c) {
    return c.version == 1 && c.demo_interval_s >= 1 && c.demo_interval_s <= 86400
           && valid_durations(c.max_run_s, c.demo_duration_s, c.manual_duration_s, c.donation_duration_s);
}
RelayConfig migrate_relay_config(const LegacyRelayConfig &old) {
    RelayConfig c;
    c.demo_duration_s = old.demo_duration_s;
    c.manual_duration_s = old.manual_duration_s;
    c.donation_duration_s = old.donation_duration_s;
    c.max_run_s = old.max_run_s;
    // Old relative intervals have no unambiguous hourly equivalent. Require an
    // explicit opt-in to the new schedule, preserving all configured durations.
    c.demo_enabled = false;
    return c;
}
bool relay_operating_active(const RelayConfig &c, const RelayClock &clock) {
    if (!clock.valid)
        return false;
    const int start = c.operating_start_minute, end = c.operating_end_minute, minute = clock.minute_of_day;
    if (start == end)
        return true;
    return start < end ? minute >= start && minute < end : minute >= start || minute < end;
}
int64_t next_relay_demo_s(const RelayConfig &c, const RelayClock &clock, int64_t after_hour) {
    if (!c.demo_enabled || !clock.valid)
        return -1;
    // Iterate actual UTC minutes so Prague's skipped/repeated DST hours are
    // interpreted using the same timezone rules as the live scheduler.
    const int64_t first = clock.epoch_s - clock.second + 60;
    for (int i = 0; i < 26 * 60; i++) {
        const auto candidate = relay_clock(first + int64_t(i) * 60, true);
        if (candidate.hour_id > after_hour && candidate.minute_of_day % 60 == c.demo_minute
            && relay_operating_active(c, candidate))
            return candidate.epoch_s - clock.epoch_s;
    }
    return -1;
}
const char *run_source_name(RunSource source) {
    switch (source) {
    case RunSource::Manual:
        return "manual";
    case RunSource::Donation:
        return "donation";
    case RunSource::Schedule:
        return "schedule";
    case RunSource::Preview:
        return "preview";
    default:
        return "idle";
    }
}
void PowerController::configure(const RelayConfig &, int64_t) {
    last_epoch_s = -1;
}
bool PowerController::manual_start(const RelayConfig &c, int seconds, int64_t now) {
    if (seconds < 1 || seconds > c.max_run_s)
        return false;
    automation_paused = false;
    unrestricted_until_ms = std::max(unrestricted_until_ms, now + int64_t(seconds) * 1000);
    unrestricted_source = RunSource::Manual;
    until_ms = std::max(relay_on ? until_ms : int64_t(0), now + int64_t(seconds) * 1000);
    relay_on = true;
    source = RunSource::Manual;
    return true;
}
bool PowerController::preview(const RelayConfig &c, int seconds, int64_t now) {
    if (relay_on || seconds < 1 || seconds > c.max_run_s)
        return false;
    relay_on = true;
    source = RunSource::Preview;
    until_ms = now + int64_t(seconds) * 1000;
    unrestricted_until_ms = until_ms;
    unrestricted_source = RunSource::Preview;
    return true;
}
bool PowerController::donation(const RelayConfig &c, int64_t now, const RelayClock &clock) {
    if (automation_paused || !relay_operating_active(c, clock))
        return false;
    until_ms = std::min(now + int64_t(c.max_run_s) * 1000, std::max(relay_on ? until_ms : int64_t(0), now)
                                                               + int64_t(c.donation_duration_s) * 1000);
    relay_on = true;
    source = RunSource::Donation;
    return true;
}
void PowerController::stop() {
    relay_on = false;
    until_ms = 0;
    unrestricted_until_ms = 0;
    source = RunSource::Idle;
    automation_paused = true;
}
void PowerController::resume(const RelayConfig &c, int64_t now) {
    automation_paused = false;
    configure(c, now);
}
void PowerController::tick(const RelayConfig &c, int64_t now, const RelayClock &clock) {
    const bool within = relay_operating_active(c, clock);
    // At closing time drop only automatic/paid runtime. Explicit manual/preview
    // runtime must survive a payment that happened to overlap that run.
    if (relay_on && !within) {
        until_ms = unrestricted_until_ms;
        source = unrestricted_source;
    }
    if (relay_on && now >= until_ms) {
        relay_on = false;
        until_ms = 0;
        unrestricted_until_ms = 0;
        source = RunSource::Idle;
    }
    const int64_t previous = last_epoch_s;
    last_epoch_s = clock.valid ? clock.epoch_s : -1;
    if (!c.demo_enabled || automation_paused || !within || previous < 0 || clock.epoch_s <= previous
        || clock.epoch_s - previous > 2)
        return;
    if (clock.minute_of_day % 60 != c.demo_minute || clock.second != 0 || clock.hour_id <= last_schedule_hour)
        return;
    // Consume a busy slot as well: no delayed replay after a manual/paid run.
    last_schedule_hour = clock.hour_id;
    if (!relay_on) {
        relay_on = true;
        source = RunSource::Schedule;
        until_ms = now + int64_t(c.demo_duration_s) * 1000;
    }
}
