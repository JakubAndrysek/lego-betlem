#include "board_state.h"
#include <cassert>
int main() {
    BootHold button;
    assert(!button.update(false, 0));
    assert(!button.update(true, 100));
    assert(!button.update(true, 3099));
    assert(button.update(true, 3100));
    assert(!button.update(true, 9000));
    button.update(false, 9100);
    assert(!button.update(true, 9200));
    assert(button.update(true, 12200));
    BoardState s;
    s.wifi_configured = true;
    assert(led_color(s, 0).b > 0);
    assert(led_color(s, 500).b == 0);
    s.ap_active = true;
    s.wifi_configured = false;
    assert(led_color(s, 0).r > 0 && led_color(s, 0).g > 0);
    s.connected = true;
    assert(led_color(s, 500).g > 0);
    s.service_mode = true;
    assert(led_color(s, 0).r > 0 && led_color(s, 0).g > 0);
    s.relay_on = true;
    assert(led_color(s, 0).r > 0 && led_color(s, 0).b > 0);
    s.button_down = true;
    assert(led_color(s, 0).g > 0 && led_color(s, 0).b > 0);
}
