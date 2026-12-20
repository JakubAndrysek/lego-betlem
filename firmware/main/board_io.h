#pragma once
#include "board_state.h"
void board_io_init();
bool board_boot_pressed();
void board_show_status(const BoardState &state, int64_t now_ms);
