#pragma once
#include <cstdint>
struct BoardState {
    bool relay_on = false, connected = false, ap_active = false, wifi_configured = false;
    bool service_mode = false, button_down = false;
};
struct LedColor {
    uint8_t r = 0, g = 0, b = 0;
};
LedColor led_color(const BoardState &state, int64_t now_ms);
class BootHold {
    int64_t since = 0;
    bool pressed = false, fired = false;

public:
    bool update(bool down, int64_t now_ms);
};
