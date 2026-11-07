#pragma once
#include <cstdint>
struct RelayConfig {
    uint32_t version=1;
    bool demo_enabled=false;
    int demo_interval_s=900;
    int demo_duration_s=20;
    int manual_duration_s=120;
    int donation_duration_s=120;
    int max_run_s=900;
};
bool valid_relay_config(const RelayConfig &c);
enum class RunSource { Idle, Manual, Donation, Schedule };
const char *run_source_name(RunSource source);
class PowerController {
public:
    bool relay_on=false, automation_paused=false;
    RunSource source=RunSource::Idle;
    int64_t until_ms=0, next_demo_ms=0;
    void configure(const RelayConfig &c,int64_t now);
    bool manual_start(const RelayConfig &c,int seconds,int64_t now);
    bool donation(const RelayConfig &c,int64_t now);
    void stop();
    void resume(const RelayConfig &c,int64_t now);
    void tick(const RelayConfig &c,int64_t now);
};
