#pragma once
#define MEGA_RELAY_PIN 14
#define RESERVED_RELAY_PIN 13
// 1 = HIGH activates the relay (Wokwi LED); 0 = LOW activates it.
#ifndef RELAY_ACTIVE_LEVEL
#define RELAY_ACTIVE_LEVEL 0
#endif
static_assert(RELAY_ACTIVE_LEVEL == 0 || RELAY_ACTIVE_LEVEL == 1, "RELAY_ACTIVE_LEVEL must be 0 or 1");
constexpr int RELAY_INACTIVE_LEVEL = 1 - RELAY_ACTIVE_LEVEL;

#define RGB_LED_PIN 48
#define BOOT_BUTTON_PIN 0
