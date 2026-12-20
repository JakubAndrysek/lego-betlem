#pragma once
#include "esp_http_server.h"

bool web_uses_tls();
const char *web_scheme();
esp_err_t web_start_server(httpd_handle_t *server, const httpd_config_t &config);
void web_security_headers(httpd_req_t *request);
