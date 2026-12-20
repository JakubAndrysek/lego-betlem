#pragma once
#include <cstdint>
constexpr int LIGHT_COUNT = 18;
constexpr int LIGHT_PINS[LIGHT_COUNT] = {4, 5, 6, 7, 8, 9, 10, 11, 1, 2, 12, 15, 16, 17, 18, 21, 38, 47};
enum class LightEffect : int { Steady, Blink, Breathe, Candle };
struct LightChannel {
    char name[40]{};
    int pin = 0;
    bool enabled = false;
    LightEffect effect = LightEffect::Steady;
    int brightness = 70, min_brightness = 10, period_ms = 2000, on_ms = 500, off_ms = 500;
    int delay_s = 0, early_off_s = 0, fade_in_s = 5, fade_out_s = 5;
};
struct LightingConfig {
    uint32_t version = 1;
    bool enabled = true;
    int start_minute = 960, end_minute = 0;
    LightChannel channels[LIGHT_COUNT];
};
LightingConfig default_lighting_config();
bool allowed_light_pin(int pin);
bool valid_lighting_config(const LightingConfig &c);
int lighting_window_seconds(const LightingConfig &c);
bool lighting_schedule_active(const LightingConfig &c, int local_second);
const char *light_effect_name(LightEffect effect);
bool parse_light_effect(const char *name, LightEffect &effect);
int lighting_level(const LightingConfig &c, int id, bool clock_valid, int local_second, int64_t monotonic_ms,
                   int fraction_ms = 0);
class LightPreview {
    int channel = -2;
    int64_t started = 0, until = 0;

public:
    bool start(const LightingConfig &c, int channel_id, int seconds, int64_t now);
    void stop() {
        channel = -2;
        until = 0;
    }
    int remaining_s(int64_t now) const;
    int selected(int64_t now) const {
        return remaining_s(now) ? channel : -2;
    }
    int level(const LightingConfig &c, int id, bool clock_valid, int local_second, int64_t now,
              int fraction_ms = 0) const;
};
