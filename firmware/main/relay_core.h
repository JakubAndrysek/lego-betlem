#pragma once
#include <cstdint>
struct LegacyRelayConfig {
    uint32_t version = 1;
    bool demo_enabled = false;
    int demo_interval_s = 900, demo_duration_s = 20, manual_duration_s = 120, donation_duration_s = 120,
        max_run_s = 900;
};
struct RelayConfig {
    uint32_t version = 2;
    bool demo_enabled = false;
    int demo_minute = 0, demo_duration_s = 20, manual_duration_s = 120, donation_duration_s = 120,
        max_run_s = 900;
    int operating_start_minute = 960, operating_end_minute = 0;
};
struct RelayClock {
    bool valid = false;
    int64_t epoch_s = 0, hour_id = -1;
    int minute_of_day = 0, second = 0;
};
RelayClock relay_clock(int64_t epoch_s, bool synchronized);
bool valid_relay_config(const RelayConfig &c);
bool valid_legacy_relay_config(const LegacyRelayConfig &c);
RelayConfig migrate_relay_config(const LegacyRelayConfig &c);
bool relay_operating_active(const RelayConfig &c, const RelayClock &clock);
int64_t next_relay_demo_s(const RelayConfig &c, const RelayClock &clock, int64_t after_hour = -1);
enum class RunSource { Idle, Manual, Donation, Schedule, Preview };
const char *run_source_name(RunSource source);
class PowerController {
    int64_t last_epoch_s = -1, last_schedule_hour = -1;
    int64_t unrestricted_until_ms = 0;
    RunSource unrestricted_source = RunSource::Manual;

public:
    bool relay_on = false, automation_paused = false;
    RunSource source = RunSource::Idle;
    int64_t until_ms = 0;
    int64_t consumed_demo_hour() const {
        return last_schedule_hour;
    }
    void configure(const RelayConfig &c, int64_t now);
    bool manual_start(const RelayConfig &c, int seconds, int64_t now);
    bool preview(const RelayConfig &c, int seconds, int64_t now);
    bool donation(const RelayConfig &c, int64_t now, const RelayClock &clock);
    void stop();
    void resume(const RelayConfig &c, int64_t now);
    void tick(const RelayConfig &c, int64_t now, const RelayClock &clock);
};
