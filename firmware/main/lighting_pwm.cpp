#include "lighting_pwm.h"
#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "freertos/FreeRTOS.h"
#include "hal/gpio_ll.h"
#include "soc/gpio_struct.h"
#include "esp_check.h"
namespace {
#ifdef CONFIG_BETLEM_DRIVE_OUTPUTS
portMUX_TYPE pwm_lock = portMUX_INITIALIZER_UNLOCKED;
uint8_t duty[LIGHT_COUNT]{}, pending_duty[LIGHT_COUNT]{};
// Runtime copy in internal DRAM: ISR must never fetch pin data from flash.
int pwm_pins[LIGHT_COUNT]{};
int phase = 0;
gptimer_handle_t timer = nullptr;
// 100 brightness steps at 100 Hz, independent of the eight-channel LEDC limit.
// The ISR only compares bytes and writes GPIO registers. No locks that sleep,
// allocation, floating point, logging or effect evaluation run here.
bool IRAM_ATTR pwm_tick(gptimer_handle_t, const gptimer_alarm_event_data_t *, void *) {
    portENTER_CRITICAL_ISR(&pwm_lock);
    for (int i = 0; i < LIGHT_COUNT; i++) {
        if (phase == 0) {
            duty[i] = pending_duty[i];
            gpio_ll_set_level(&GPIO, pwm_pins[i], duty[i] > 0);
        } else if (phase == duty[i])
            gpio_ll_set_level(&GPIO, pwm_pins[i], 0);
    }
    if (++phase == 100)
        phase = 0;
    portEXIT_CRITICAL_ISR(&pwm_lock);
    return false;
}
#endif
}
void lighting_pwm_init() {
#ifdef CONFIG_BETLEM_DRIVE_OUTPUTS
    for (int i = 0; i < LIGHT_COUNT; i++) {
        const int pin = LIGHT_PINS[i];
        pwm_pins[i] = pin;
        ESP_ERROR_CHECK(gpio_set_level(gpio_num_t(pin), 0));
        ESP_ERROR_CHECK(gpio_set_direction(gpio_num_t(pin), GPIO_MODE_OUTPUT));
    }
    gptimer_config_t config{};
    config.clk_src = GPTIMER_CLK_SRC_DEFAULT;
    config.direction = GPTIMER_COUNT_UP;
    config.resolution_hz = 1000000;
    ESP_ERROR_CHECK(gptimer_new_timer(&config, &timer));
    gptimer_event_callbacks_t callbacks{};
    callbacks.on_alarm = pwm_tick;
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(timer, &callbacks, nullptr));
    gptimer_alarm_config_t alarm{};
    alarm.alarm_count = 100;
    alarm.reload_count = 0;
    alarm.flags.auto_reload_on_alarm = true;
    ESP_ERROR_CHECK(gptimer_set_alarm_action(timer, &alarm));
    ESP_ERROR_CHECK(gptimer_enable(timer));
    ESP_ERROR_CHECK(gptimer_start(timer));
#endif
}
void lighting_pwm_write(const LightingConfig &config, const int *levels) {
#ifdef CONFIG_BETLEM_DRIVE_OUTPUTS
    uint8_t next[LIGHT_COUNT]{};
    for (int i = 0; i < LIGHT_COUNT; i++)
        for (int p = 0; p < LIGHT_COUNT; p++)
            if (config.channels[i].pin == LIGHT_PINS[p])
                next[p] = uint8_t(levels[i]);
    portENTER_CRITICAL(&pwm_lock);
    for (int i = 0; i < LIGHT_COUNT; i++)
        pending_duty[i] = next[i];
    portEXIT_CRITICAL(&pwm_lock);
#else
    (void)config;
    (void)levels;
#endif
}
