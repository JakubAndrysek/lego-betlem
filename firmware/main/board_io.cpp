#include "board_io.h"
#include "board_pins.h"
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "esp_log.h"
namespace {
rmt_channel_handle_t channel = nullptr;
rmt_encoder_handle_t encoder = nullptr;
int previous_color = -1;
}
void board_io_init() {
    gpio_config_t boot{};
    boot.pin_bit_mask = 1ULL << BOOT_BUTTON_PIN;
    boot.mode = GPIO_MODE_INPUT;
    boot.pull_up_en = GPIO_PULLUP_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&boot));
    rmt_tx_channel_config_t tx{};
    tx.clk_src = RMT_CLK_SRC_DEFAULT;
    tx.gpio_num = gpio_num_t(RGB_LED_PIN);
    tx.mem_block_symbols = 64;
    tx.resolution_hz = 10000000;
    tx.trans_queue_depth = 1;
    ESP_ERROR_CHECK(rmt_new_tx_channel(&tx, &channel));
    rmt_copy_encoder_config_t copy{};
    ESP_ERROR_CHECK(rmt_new_copy_encoder(&copy, &encoder));
    ESP_ERROR_CHECK(rmt_enable(channel));
    board_show_status(BoardState{}, 0);
    ESP_LOGI("board", "RGB status LED on GPIO%d; hold BOOT GPIO%d for 3s for service AP", RGB_LED_PIN,
             BOOT_BUTTON_PIN);
}
bool board_boot_pressed() {
    return gpio_get_level(gpio_num_t(BOOT_BUTTON_PIN)) == 0;
}
void board_show_status(const BoardState &state, int64_t now) {
    const auto c = led_color(state, now);
    const int packed = (int(c.r) << 16) | (int(c.g) << 8) | c.b;
    if (packed == previous_color)
        return;
    // WS2812/SK6812: GRB, MSB first. RMT keeps timings independent of Wi-Fi interrupts.
    uint8_t bytes[] = {c.g, c.r, c.b};
    rmt_symbol_word_t symbols[25]{};
    for (int i = 0; i < 24; i++) {
        const bool bit = bytes[i / 8] & (0x80 >> (i % 8));
        symbols[i].level0 = 1;
        symbols[i].duration0 = bit ? 7 : 3;
        symbols[i].level1 = 0;
        symbols[i].duration1 = bit ? 5 : 9;
    }
    symbols[24].level0 = 0;
    symbols[24].duration0 = 1500;
    symbols[24].level1 = 0;
    symbols[24].duration1 = 1500;
    rmt_transmit_config_t tx{};
    ESP_ERROR_CHECK(rmt_transmit(channel, encoder, symbols, sizeof(symbols), &tx));
    ESP_ERROR_CHECK(rmt_tx_wait_all_done(channel, 100));
    previous_color = packed;
}
