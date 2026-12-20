#pragma once
#include "lighting_core.h"
void lighting_pwm_init();
void lighting_pwm_write(const LightingConfig &config, const int *levels);
