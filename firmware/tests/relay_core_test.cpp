#include "relay_core.h"
#include <cassert>

int main() {
    RelayConfig c;
    assert(valid_relay_config(c));
    auto invalid=c; invalid.max_run_s=0; assert(!valid_relay_config(invalid));
    invalid=c; invalid.demo_duration_s=901; assert(!valid_relay_config(invalid));
    invalid=c; invalid.demo_interval_s=0; assert(!valid_relay_config(invalid));
    PowerController p;
    p.configure(c,0); p.tick(c,1000000); assert(!p.relay_on);
    assert(!p.manual_start(c,0,0)); assert(!p.manual_start(c,901,0));
    assert(p.manual_start(c,5,1000)); assert(p.relay_on&&p.source==RunSource::Manual);
    p.tick(c,5999); assert(p.relay_on);
    p.tick(c,6000); assert(!p.relay_on&&p.source==RunSource::Idle);
    p.manual_start(c,20,0); p.manual_start(c,5,1000);
    assert(p.until_ms==20000); // A shorter request never cuts an existing run.
    assert(p.donation(c,2000)); assert(p.until_ms==140000);
    for(int i=0;i<20;i++) p.donation(c,2000);
    assert(p.until_ms==902000); // Cap remaining powered time.
    p.stop(); assert(!p.relay_on&&p.automation_paused);
    assert(!p.donation(c,3000)); assert(!p.relay_on);
    p.manual_start(c,1,4000); assert(!p.automation_paused);
    p.tick(c,5000); assert(!p.relay_on);

    c.demo_enabled=true; c.demo_interval_s=5; c.demo_duration_s=2;
    p.configure(c,0); p.tick(c,4999); assert(!p.relay_on);
    p.tick(c,5000); assert(p.relay_on&&p.source==RunSource::Schedule);
    p.tick(c,7000); assert(!p.relay_on);
    p.manual_start(c,20,8000); p.tick(c,10000);
    assert(p.until_ms==28000&&p.source==RunSource::Manual); // Skip busy demo.
    p.stop(); p.tick(c,20000); assert(!p.relay_on);
    p.resume(c,21000); p.tick(c,25999); assert(!p.relay_on);
    p.tick(c,26000); assert(p.relay_on);
    p.stop(); p.resume(c,30000); p.tick(c,100000);
    assert(p.until_ms==102000&&p.next_demo_ms==105000); // No catch-up loop.
}
