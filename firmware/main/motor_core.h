#pragma once
#include <cstdint>
#include <cstddef>
constexpr int MOTOR_COUNT = 8;
struct Phase { int pause_s, speed, direction, duration_s; };
struct MotorConfig { char name[40]; bool enabled, needs_configuration; Phase phases[2]; };
struct Config { uint32_t version; MotorConfig motors[MOTOR_COUNT]; };
struct MotorState { int stage = 0; int remaining_s = 0; int direction = 0; int duty = 0; int64_t deadline_ms = 0; };
Config default_config();
bool valid_config(const Config &config);
int legacy_duty(int speed);
class Sequencer {
public:
    MotorState motors[MOTOR_COUNT];
    bool running = false;
    int selected_motor = -1;
    bool test_mode = false;
    int64_t stop_ms = 0;
    void start(const Config &, int duration_s, int64_t now_ms, int motor_id = -1);
    void start_test(const Config &, int motor_id, int duration_s, int64_t now_ms);
    void stop();
    void tick(const Config &, int64_t now_ms);
};
bool parse_transaction_id(const char *text, uint64_t &id);
