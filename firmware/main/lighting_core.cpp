#include "lighting_core.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
LightingConfig default_lighting_config() {
    LightingConfig c;
    for (int i = 0; i < LIGHT_COUNT; i++) {
        c.channels[i].pin = LIGHT_PINS[i];
        std::snprintf(c.channels[i].name, sizeof(c.channels[i].name), "Světlo %d", i + 1);
    }
    return c;
}
bool allowed_light_pin(int pin) {
    for (int p : LIGHT_PINS)
        if (pin == p)
            return true;
    return false;
}
int lighting_window_seconds(const LightingConfig &c) {
    return (c.end_minute - c.start_minute + 1440) % 1440 * 60;
}
bool valid_lighting_config(const LightingConfig &c) {
    if (c.version != 1 || c.start_minute < 0 || c.start_minute >= 1440 || c.end_minute < 0
        || c.end_minute >= 1440 || c.start_minute == c.end_minute)
        return false;
    const int window = lighting_window_seconds(c);
    for (int i = 0; i < LIGHT_COUNT; i++) {
        const auto &l = c.channels[i];
        if (!std::memchr(l.name, 0, sizeof(l.name)) || !allowed_light_pin(l.pin))
            return false;
        for (int j = 0; j < i; j++)
            if (c.channels[j].pin == l.pin)
                return false;
        if (int(l.effect) < 0 || int(l.effect) > 3 || l.brightness < 0 || l.brightness > 100
            || l.min_brightness < 0 || l.min_brightness > l.brightness || l.period_ms < 200
            || l.period_ms > 60000 || l.on_ms < 100 || l.on_ms > 60000 || l.off_ms < 100 || l.off_ms > 60000
            || l.delay_s < 0 || l.delay_s > 86399 || l.early_off_s < 0 || l.early_off_s > 86399
            || l.delay_s + l.early_off_s >= window || l.fade_in_s < 0 || l.fade_in_s > 3600
            || l.fade_out_s < 0 || l.fade_out_s > 3600
            || l.fade_in_s + l.fade_out_s > window - l.delay_s - l.early_off_s)
            return false;
    }
    return true;
}
bool lighting_schedule_active(const LightingConfig &c, int second) {
    if (!c.enabled || second < 0 || second >= 86400)
        return false;
    const int elapsed = (second - c.start_minute * 60 + 86400) % 86400;
    return elapsed < lighting_window_seconds(c);
}
const char *light_effect_name(LightEffect e) {
    switch (e) {
    case LightEffect::Blink:
        return "blink";
    case LightEffect::Breathe:
        return "breathe";
    case LightEffect::Candle:
        return "candle";
    default:
        return "steady";
    }
}
bool parse_light_effect(const char *name, LightEffect &effect) {
    if (!name)
        return false;
    for (int i = 0; i < 4; i++)
        if (!std::strcmp(name, light_effect_name(LightEffect(i)))) {
            effect = LightEffect(i);
            return true;
        }
    return false;
}
static uint32_t noise(uint32_t value) {
    value ^= value >> 16;
    value *= 0x7feb352dU;
    value ^= value >> 15;
    value *= 0x846ca68bU;
    return value ^ (value >> 16);
}
static double effect_level(const LightChannel &l, int id, int64_t ms) {
    switch (l.effect) {
    case LightEffect::Blink:
        return ms % (l.on_ms + l.off_ms) < l.on_ms ? l.brightness : 0;
    case LightEffect::Breathe: {
        const double phase = double(ms % l.period_ms) / l.period_ms;
        return l.min_brightness
               + (l.brightness - l.min_brightness) * (0.5 - 0.5 * std::cos(phase * 6.283185307179586));
    }
    case LightEffect::Candle: {
        const int interval = std::max(20, l.period_ms / 10);
        const uint32_t sample = uint32_t(ms / interval);
        const double first = noise(sample + uint32_t(id) * 7919U) % 1001 / 1000.0;
        const double next = noise(sample + 1 + uint32_t(id) * 7919U) % 1001 / 1000.0;
        const double fraction = double(ms % interval) / interval;
        return l.min_brightness + (l.brightness - l.min_brightness) * (first + (next - first) * fraction);
    }
    default:
        return l.brightness;
    }
}
static int enveloped(const LightChannel &l, int id, int64_t elapsed, int64_t duration, int fade_in,
                     int fade_out, int64_t effect_ms) {
    if (elapsed < 0 || elapsed >= duration)
        return 0;
    double scale = 1;
    if (fade_in > 0)
        scale = std::min(scale, double(elapsed) / (fade_in * 1000));
    if (fade_out > 0)
        scale = std::min(scale, double(duration - elapsed) / (fade_out * 1000));
    return std::clamp(int(std::lround(effect_level(l, id, std::max<int64_t>(0, effect_ms)) * scale)), 0, 100);
}
int lighting_level(const LightingConfig &c, int id, bool clock_valid, int second, int64_t ms,
                   int fraction_ms) {
    if (id < 0 || id >= LIGHT_COUNT || !clock_valid || !lighting_schedule_active(c, second)
        || !c.channels[id].enabled)
        return 0;
    const auto &l = c.channels[id];
    const int elapsed = (second - c.start_minute * 60 + 86400) % 86400 - l.delay_s;
    return enveloped(l, id, int64_t(elapsed) * 1000 + std::clamp(fraction_ms, 0, 999),
                     int64_t(lighting_window_seconds(c) - l.delay_s - l.early_off_s) * 1000, l.fade_in_s,
                     l.fade_out_s, ms);
}
bool LightPreview::start(const LightingConfig &c, int id, int seconds, int64_t now) {
    if (!valid_lighting_config(c) || id < -1 || id >= LIGHT_COUNT || seconds < 1 || seconds > 60)
        return false;
    channel = id;
    started = now;
    until = now + int64_t(seconds) * 1000;
    return true;
}
int LightPreview::remaining_s(int64_t now) const {
    return channel != -2 && now < until ? int((until - now + 999) / 1000) : 0;
}
int LightPreview::level(const LightingConfig &c, int id, bool valid, int second, int64_t now,
                        int fraction_ms) const {
    if (id < 0 || id >= LIGHT_COUNT)
        return 0;
    if (!remaining_s(now))
        return lighting_level(c, id, valid, second, now, fraction_ms);
    if (channel >= 0 && id != channel)
        return lighting_level(c, id, valid, second, now, fraction_ms);
    if (channel == -1 && !c.channels[id].enabled)
        return 0;
    const auto &l = c.channels[id];
    const int half = int((until - started) / 2000);
    return enveloped(l, id, now - started, until - started, std::min(l.fade_in_s, half),
                     std::min(l.fade_out_s, half), now - started);
}
