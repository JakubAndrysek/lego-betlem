#include "motor_core.h"
#include <cstdio>
#include <cstring>
#include <limits>
Config default_config() {
    Config c{}; c.version = 1;
    const Phase recovered[4][2] = {
        {{5,70,1,3},{0,10,1,20}}, {{7,99,1,3},{0,94,1,20}},
        {{2,75,1,5},{0,47,1,0}}, {{1,50,1,2},{0,30,0,0}}
    };
    for (int m=0;m<MOTOR_COUNT;m++) {
        auto &v=c.motors[m]; std::snprintf(v.name,sizeof(v.name),"Motor %d",m);
        v.enabled=m<3; v.needs_configuration=m>=3;
        if (m<4) for(int p=0;p<2;p++) v.phases[p]=recovered[m][p];
    }
    return c;
}
bool valid_config(const Config &c) {
    if(c.version!=1) return false;
    for(const auto &m:c.motors) {
        if(!std::memchr(m.name,0,sizeof(m.name)) || (m.enabled&&m.needs_configuration)) return false;
        for(const auto &p:m.phases)
            if(p.pause_s<0||p.pause_s>99||p.speed<0||p.speed>99||p.direction<0||p.direction>2||p.duration_s<0||p.duration_s>99) return false;
    }
    return true;
}
int legacy_duty(int speed) { return 80 + speed*175/99; }
void Sequencer::stop() { running=false; test_mode=false; stop_ms=0; for(auto &m:motors) m=MotorState{}; }
void Sequencer::start(const Config &c,int seconds,int64_t now,int motor_id) {
    stop(); selected_motor=motor_id; running=true; stop_ms=now+int64_t(seconds)*1000;
    for(int i=0;i<MOTOR_COUNT;i++) motors[i].deadline_ms=now+int64_t(c.motors[i].phases[0].pause_s)*1000;
    tick(c,now);
}
void Sequencer::start_test(const Config &c,int motor_id,int seconds,int64_t now) {
    stop(); selected_motor=motor_id; test_mode=true; running=true;
    stop_ms=now+int64_t(seconds)*1000;
    auto &s=motors[motor_id];const auto &p=c.motors[motor_id].phases[0];
    s.stage=1;s.deadline_ms=stop_ms;s.remaining_s=seconds;s.direction=p.direction;s.duty=legacy_duty(p.speed);
}
void Sequencer::tick(const Config &c,int64_t now) {
    if(!running) return;
    if(now>=stop_ms) {stop();return;}
    if(test_mode){motors[selected_motor].remaining_s=int((stop_ms-now+999)/1000);return;}
    for(int i=0;i<MOTOR_COUNT;i++) {
        auto &s=motors[i]; const auto &m=c.motors[i];
        if((selected_motor>=0&&selected_motor!=i)||!m.enabled||(m.phases[0].duration_s==0&&m.phases[1].duration_s==0)) {s=MotorState{};continue;}
        // Bounded transitions handle zero-length phases without spinning.
        for(int n=0;n<4&&now>=s.deadline_ms;n++) {
            s.stage=(s.stage+1)%4;
            const auto &p=m.phases[s.stage/2];
            s.deadline_ms=now+int64_t(s.stage%2?p.duration_s:p.pause_s)*1000;
        }
        const auto &p=m.phases[s.stage/2];
        const bool active=s.stage%2&&p.duration_s>0&&p.direction!=0;
        s.direction=active?p.direction:0; s.duty=active?legacy_duty(p.speed):0;
        s.remaining_s=int((s.deadline_ms-now+999)/1000);
    }
}
bool parse_transaction_id(const char *s,uint64_t &id) {
    if(!s||!*s) return false;
    uint64_t n=0;
    for(;*s;s++) {
        if(*s<'0'||*s>'9') return false;
        unsigned digit=*s-'0';
        if(n>(std::numeric_limits<uint64_t>::max()-digit)/10) return false;
        n=n*10+digit;
    }
    if(n==0) return false;
    id=n;return true;
}
