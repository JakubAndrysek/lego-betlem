#pragma once
#include "esp_http_server.h"
#include "cJSON.h"
void lighting_init();
void lighting_register_routes(httpd_handle_t server);
void lighting_add_status(cJSON *status);
