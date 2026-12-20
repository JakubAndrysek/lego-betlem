#include "board_state.h"
bool BootHold::update(bool down, int64_t now) {
    if (!down) {
        pressed = false;
        fired = false;
        return false;
    }
    if (!pressed) {
        pressed = true;
        since = now;
    }
    if (!fired && now - since >= 3000) {
        fired = true;
        return true;
    }
    return false;
}
LedColor led_color(const BoardState &s, int64_t now) {
    // One third of the previous channel levels (8-bit values round down).
    const bool blink = (now % 1000) < 400;
    if (s.button_down)
        return {5, 5, 5};
    if (s.relay_on)
        return {8, 0, 8};
    if (s.service_mode || (!s.connected && s.ap_active && !s.wifi_configured))
        return blink ? LedColor{8, 4, 0} : LedColor{};
    if (s.connected)
        return {0, 5, 0};
    if (s.wifi_configured)
        return blink ? LedColor{0, 0, 8} : LedColor{};
    return blink ? LedColor{8, 4, 0} : LedColor{};
}
