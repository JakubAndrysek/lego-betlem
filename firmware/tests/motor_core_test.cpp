#include "motor_core.h"
#include <cassert>
#include <cstdint>
int main(){
    auto c=default_config();assert(valid_config(c));assert(c.motors[0].phases[0].speed==70);
    assert(c.motors[2].phases[1].duration_s==0);assert(!c.motors[3].enabled&&c.motors[3].needs_configuration);
    c.motors[3].enabled=true;assert(!valid_config(c));c=default_config();
    c.motors[0].phases[0].speed=100;assert(!valid_config(c));c=default_config();
    c.motors[0].phases[0].direction=255;assert(!valid_config(c));c=default_config();
    assert(legacy_duty(0)==80&&legacy_duty(70)==203&&legacy_duty(99)==255);
    Sequencer e;e.start(c,20,1000);assert(e.running&&e.motors[0].direction==0);
    e.tick(c,5999);assert(e.motors[0].direction==0);
    e.tick(c,6000);assert(e.motors[0].direction==1&&e.motors[0].duty==203);
    e.tick(c,9000);assert(e.motors[0].stage==3&&e.motors[0].duty==97); // zero pause transitions immediately
    e.tick(c,21000);assert(!e.running&&e.motors[0].duty==0);
    e.start(c,10,0,1);e.tick(c,8000);assert(e.motors[0].duty==0&&e.motors[1].duty==255);
    e.stop();assert(!e.running&&e.motors[1].duty==0);
    e.start_test(c,0,5,0);assert(e.motors[0].duty==203&&e.motors[1].duty==0);
    e.tick(c,4999);assert(e.running&&e.motors[0].direction==1);
    e.tick(c,5000);assert(!e.running&&e.motors[0].duty==0);
    c=default_config();c.motors[0].phases[0].duration_s=0;c.motors[0].phases[1].duration_s=0;e.start(c,10,0);assert(e.motors[0].duty==0);
    uint64_t id=0;assert(parse_transaction_id("18446744073709551615",id)&&id==UINT64_MAX);
    assert(!parse_transaction_id("18446744073709551616",id));assert(!parse_transaction_id("-1",id));assert(!parse_transaction_id("1x",id));assert(!parse_transaction_id("0",id));
}
