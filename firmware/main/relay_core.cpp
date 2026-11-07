#include "relay_core.h"
#include <algorithm>
bool valid_relay_config(const RelayConfig &c) {
    return c.version==1 && c.max_run_s>=1 && c.max_run_s<=3600 &&
        c.demo_interval_s>=1 && c.demo_interval_s<=86400 &&
        c.demo_duration_s>=1 && c.demo_duration_s<=c.max_run_s &&
        c.manual_duration_s>=1 && c.manual_duration_s<=c.max_run_s &&
        c.donation_duration_s>=1 && c.donation_duration_s<=c.max_run_s;
}
const char *run_source_name(RunSource source) {
    switch(source) {
        case RunSource::Manual:return "manual";
        case RunSource::Donation:return "donation";
        case RunSource::Schedule:return "schedule";
        default:return "idle";
    }
}
void PowerController::configure(const RelayConfig &c,int64_t now) {
    next_demo_ms=c.demo_enabled?now+int64_t(c.demo_interval_s)*1000:0;
}
bool PowerController::manual_start(const RelayConfig &c,int seconds,int64_t now) {
    if(seconds<1 || seconds>c.max_run_s)return false;
    automation_paused=false;
    until_ms=std::max(relay_on?until_ms:int64_t(0),now+int64_t(seconds)*1000);
    relay_on=true;source=RunSource::Manual;return true;
}
bool PowerController::donation(const RelayConfig &c,int64_t now) {
    if(automation_paused)return false;
    until_ms=std::min(now+int64_t(c.max_run_s)*1000,
        std::max(relay_on?until_ms:int64_t(0),now)+int64_t(c.donation_duration_s)*1000);
    relay_on=true;source=RunSource::Donation;return true;
}
void PowerController::stop() {
    relay_on=false;until_ms=0;source=RunSource::Idle;automation_paused=true;
}
void PowerController::resume(const RelayConfig &c,int64_t now) {
    automation_paused=false;configure(c,now);
}
void PowerController::tick(const RelayConfig &c,int64_t now) {
    if(relay_on && now>=until_ms){relay_on=false;until_ms=0;source=RunSource::Idle;}
    if(!c.demo_enabled || automation_paused || now<next_demo_ms)return;
    next_demo_ms=now+int64_t(c.demo_interval_s)*1000;
    if(!relay_on){relay_on=true;source=RunSource::Schedule;until_ms=now+int64_t(c.demo_duration_s)*1000;}
}
