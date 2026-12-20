#include "relay_core.h"
#include <cassert>
#include <cstdlib>
#include <ctime>

static RelayClock clock_at(int year, int month, int day, int hour, int minute, int second = 0, int dst = -1) {
    tm t{};
    t.tm_year = year - 1900;
    t.tm_mon = month - 1;
    t.tm_mday = day;
    t.tm_hour = hour;
    t.tm_min = minute;
    t.tm_sec = second;
    t.tm_isdst = dst;
    return relay_clock(std::mktime(&t), true);
}
int main() {
    setenv("TZ", "CET-1CEST,M3.5.0/2,M10.5.0/3", 1);
    tzset();
    RelayConfig c;
    assert(valid_relay_config(c));
    assert(c.version == 2);
    auto bad = c;
    bad.demo_minute = 60;
    assert(!valid_relay_config(bad));
    bad = c;
    bad.operating_end_minute = 1440;
    assert(!valid_relay_config(bad));
    bad = c;
    bad.demo_duration_s = 901;
    assert(!valid_relay_config(bad));
    assert(!relay_operating_active(c, {}));
    assert(relay_operating_active(c, clock_at(2026, 12, 3, 16, 0)));
    assert(!relay_operating_active(c, clock_at(2026, 12, 3, 0, 0)));
    c.operating_start_minute = 22 * 60;
    c.operating_end_minute = 2 * 60;
    assert(relay_operating_active(c, clock_at(2026, 12, 3, 23, 0)));
    assert(relay_operating_active(c, clock_at(2026, 12, 4, 1, 59)));
    assert(!relay_operating_active(c, clock_at(2026, 12, 4, 2, 0)));
    c.operating_start_minute = c.operating_end_minute = 0;
    assert(relay_operating_active(c, clock_at(2026, 12, 3, 2, 0)));
    PowerController p;
    p.configure(c, 0);
    assert(!p.manual_start(c, 0, 0));
    assert(p.manual_start(c, 5, 1000));
    p.tick(c, 5999, {});
    assert(p.relay_on);
    p.tick(c, 6000, {});
    assert(!p.relay_on);
    p.stop();
    assert(!p.donation(c, 0, clock_at(2026, 12, 3, 16, 0)));
    assert(p.preview(c, 2, 100));
    assert(p.automation_paused && p.source == RunSource::Preview);
    assert(!p.preview(c, 1, 101));
    p.tick(c, 2100, {});
    assert(!p.relay_on && p.automation_paused);
    p.resume(c, 3000);
    assert(!p.donation(c, 3000, {}));
    assert(p.donation(c, 3000, clock_at(2026, 12, 3, 16, 0)));
    for (int i = 0; i < 20; i++)
        p.donation(c, 3000, clock_at(2026, 12, 3, 16, 0));
    assert(p.until_ms == 903000);
    p.stop();
    p.resume(c, 0);
    c.demo_enabled = true;
    c.demo_minute = 15;
    c.demo_duration_s = 2;
    p.tick(c, 0, clock_at(2026, 12, 3, 16, 14, 59));
    assert(!p.relay_on);
    p.tick(c, 1000, clock_at(2026, 12, 3, 16, 15));
    assert(p.relay_on && p.source == RunSource::Schedule);
    p.tick(c, 3000, clock_at(2026, 12, 3, 16, 15, 2));
    assert(!p.relay_on);
    p.tick(c, 3100, clock_at(2026, 12, 3, 16, 15));
    assert(!p.relay_on); // Clock correction cannot replay.
    p.configure(c, 4000);
    p.tick(c, 4000, clock_at(2026, 12, 3, 16, 15));
    assert(!p.relay_on);
    p.tick(c, 4500, clock_at(2026, 12, 3, 16, 15, 1));
    assert(!p.relay_on);
    p.tick(c, 5000, clock_at(2026, 12, 3, 17, 14, 59));
    p.tick(c, 6000, clock_at(2026, 12, 3, 17, 15));
    assert(p.relay_on);
    p.stop();
    p.resume(c, 0); // No boot/resume catch-up partway into a selected minute.
    p.tick(c, 0, clock_at(2026, 12, 3, 18, 15, 20));
    assert(!p.relay_on);
    p.tick(c, 1000, clock_at(2026, 12, 3, 19, 15));
    assert(!p.relay_on); // Large time jump skipped.
    p.tick(c, 1500, clock_at(2026, 12, 3, 19, 15, 1));
    assert(!p.relay_on);
    p.tick(c, 2000, clock_at(2026, 12, 3, 20, 14, 59));
    p.manual_start(c, 10, 2000);
    p.tick(c, 3000, clock_at(2026, 12, 3, 20, 15));
    assert(p.source == RunSource::Manual);
    p.tick(c, 12000, clock_at(2026, 12, 3, 20, 15, 9));
    assert(!p.relay_on);
    c.operating_start_minute = 16 * 60;
    c.operating_end_minute = 17 * 60;
    p.donation(c, 0, clock_at(2026, 12, 3, 16, 59, 59));
    assert(p.relay_on);
    p.tick(c, 1000, clock_at(2026, 12, 3, 17, 0));
    assert(!p.relay_on);
    assert(!p.donation(c, 1000, clock_at(2026, 12, 3, 17, 0)));
    assert(p.preview(c, 1, 1000));
    p.tick(c, 1500, clock_at(2026, 12, 3, 17, 0));
    assert(p.relay_on);
    p.tick(c, 2000, {});
    assert(!p.relay_on);
    assert(next_relay_demo_s(c, clock_at(2026, 12, 3, 16, 14, 59)) == 1);
    assert(next_relay_demo_s(c, {}) == -1);
    PowerController mixed;
    mixed.manual_start(c, 120, 0);
    mixed.donation(c, 5000, clock_at(2026, 12, 3, 16, 59, 55));
    mixed.tick(c, 10000, clock_at(2026, 12, 3, 17, 0));
    assert(mixed.relay_on && mixed.until_ms == 120000 && mixed.source == RunSource::Manual);
    mixed.tick(c, 120000, clock_at(2026, 12, 3, 17, 1, 50));
    assert(!mixed.relay_on);
    mixed.stop();
    mixed.preview(c, 120, 0);
    mixed.automation_paused = false;
    mixed.donation(c, 5000, clock_at(2026, 12, 3, 16, 59, 55));
    mixed.tick(c, 10000, clock_at(2026, 12, 3, 17, 0));
    assert(mixed.relay_on && mixed.until_ms == 120000 && mixed.source == RunSource::Preview);
    // Spring forward skips the nonexistent hour; fall-back does not fire twice.
    c.operating_start_minute = c.operating_end_minute = 0;
    auto spring = clock_at(2026, 3, 29, 1, 59, 59, 0);
    c.demo_minute = 15;
    assert(next_relay_demo_s(c, spring) == 901);
    PowerController dst;
    dst.configure(c, 0);
    dst.tick(c, 0, clock_at(2026, 10, 25, 2, 14, 59, 1));
    dst.tick(c, 1000, clock_at(2026, 10, 25, 2, 15, 0, 1));
    assert(dst.relay_on);
    dst.tick(c, 3000, clock_at(2026, 10, 25, 2, 15, 2, 1));
    assert(!dst.relay_on);
    dst.tick(c, 4000, clock_at(2026, 10, 25, 2, 14, 59, 0));
    dst.tick(c, 5000, clock_at(2026, 10, 25, 2, 15, 0, 0));
    assert(!dst.relay_on);
    assert(next_relay_demo_s(c, clock_at(2026, 10, 25, 2, 16, 0, 1), dst.consumed_demo_hour())
           == 59 * 60 + 60 * 60);
    LegacyRelayConfig old{};
    old.demo_enabled = true;
    old.manual_duration_s = 42;
    old.donation_duration_s = 99;
    auto migrated = migrate_relay_config(old);
    assert(valid_relay_config(migrated));
    assert(!migrated.demo_enabled && migrated.manual_duration_s == 42 && migrated.donation_duration_s == 99);
}
