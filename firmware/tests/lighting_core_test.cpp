#include "lighting_core.h"
#include <cassert>
int main() {
    auto c = default_lighting_config();
    assert(valid_lighting_config(c));
    assert(LIGHT_COUNT == 18);
    auto bad = c;
    bad.channels[1].pin = bad.channels[0].pin;
    assert(!valid_lighting_config(bad));
    bad = c;
    bad.channels[0].pin = 14;
    assert(!valid_lighting_config(bad));
    bad = c;
    bad.channels[0].fade_in_s = 4000;
    assert(!valid_lighting_config(bad));
    bad = c;
    bad.channels[0].delay_s = 28800;
    assert(!valid_lighting_config(bad));
    bad = c;
    bad.end_minute = bad.start_minute;
    assert(!valid_lighting_config(bad));
    bad = c;
    bad.channels[0].min_brightness = 90;
    assert(!valid_lighting_config(bad));
    assert(lighting_window_seconds(c) == 28800);
    assert(!lighting_schedule_active(c, 15 * 3600 + 59 * 60));
    assert(lighting_schedule_active(c, 16 * 3600));
    assert(lighting_schedule_active(c, 86399));
    assert(!lighting_schedule_active(c, 0));
    bad = c;
    bad.end_minute = 120;
    assert(lighting_schedule_active(bad, 3600));
    assert(!lighting_schedule_active(bad, 7200));
    c.channels[0].enabled = true;
    c.channels[0].brightness = 80;
    assert(lighting_level(c, 0, false, 17 * 3600, 0) == 0);
    assert(lighting_level(c, 0, true, 16 * 3600, 0) == 0);
    assert(lighting_level(c, 0, true, 16 * 3600 + 2, 2000) == 32);
    assert(lighting_level(c, 0, true, 16 * 3600 + 2, 2500, 500) == 40); // Smooth subsecond fade.
    assert(lighting_level(c, 0, true, 17 * 3600, 0) == 80);
    assert(lighting_level(c, 0, true, 86399, 0) == 16);
    assert(lighting_level(c, 0, true, 0, 0) == 0);
    c.channels[0].effect = LightEffect::Blink;
    assert(lighting_level(c, 0, true, 17 * 3600, 0) == 80);
    assert(lighting_level(c, 0, true, 17 * 3600, 500) == 0);
    c.channels[0].effect = LightEffect::Breathe;
    assert(lighting_level(c, 0, true, 17 * 3600, 0) == 10);
    assert(lighting_level(c, 0, true, 17 * 3600, 1000) == 80);
    c.channels[0].effect = LightEffect::Candle;
    for (int t = 0; t < 10000; t += 17) {
        int level = lighting_level(c, 0, true, 17 * 3600, t);
        assert(level >= 10 && level <= 80);
    }
    c.channels[0].effect = LightEffect::Steady;
    c.channels[0].delay_s = 60;
    c.channels[0].early_off_s = 60;
    assert(lighting_level(c, 0, true, 16 * 3600 + 59, 0) == 0);
    assert(lighting_level(c, 0, true, 16 * 3600 + 65, 0) == 80);
    assert(lighting_level(c, 0, true, 86340, 0) == 0);
    // Preview ignores time/global/channel enable and expires using monotonic time.
    c.enabled = false;
    c.channels[0].enabled = false;
    LightPreview preview;
    assert(!preview.start(c, 18, 10, 0));
    assert(!preview.start(c, 0, 61, 0));
    assert(preview.start(c, 0, 10, 1000));
    assert(preview.level(c, 0, false, 0, 6000) == 80);
    assert(preview.level(c, 1, false, 0, 6000) == 0);
    assert(preview.remaining_s(11000) == 0 && preview.level(c, 0, false, 0, 11000) == 0);
    preview.stop();
    assert(preview.remaining_s(6000) == 0);
    c.enabled = true;
    c.channels[0].enabled = true;
    assert(preview.start(c, -1, 10, 0));
    assert(preview.level(c, 0, false, 0, 5000) == 80);
    assert(preview.level(c, 1, false, 0, 5000) == 0);
}
