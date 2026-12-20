#pragma once
#include <cstdint>
#include <string>
#include <functional>
#include "esp_http_server.h"
#include "esp_err.h"
enum class BankMode : int { Disabled = 0, Mock = 1, Production = 2 };
struct DeviceSettings {
    uint32_t revision = 0, bank_epoch = 0;
    BankMode bank_mode = BankMode::Disabled;
    std::string wifi_ssid, wifi_password, ap_password, mock_url, bank_token;
    bool wifi_open = false, production_armed = false;
};
// Initializes protected state, Wi-Fi manager, fallback AP, and SNTP.
void device_settings_init();
DeviceSettings device_settings_snapshot();
bool device_bank_epoch_current(uint32_t epoch);
bool device_bank_apply_if_current(uint32_t epoch, const std::function<void()> &action);
// Called without relay mutex. Serializes with settings changes and commits only matching epoch.
esp_err_t device_bank_checkpoint(uint32_t epoch, uint64_t id, bool baselined);
bool device_bank_progress(uint32_t epoch, uint64_t &id, bool &baselined);
void device_settings_register_routes(httpd_handle_t server);
// Every API with relay or donor data must call this. Mutations require CSRF too.
bool device_authorized(httpd_req_t *request, bool mutation = false);
bool device_wifi_connected();

struct DeviceNetworkStatus {
    bool connected, ap_active, wifi_configured, service_mode;
    std::string ip;
    int ap_remaining_s = 0;
    bool ap_client_connected = false;
};
DeviceNetworkStatus device_network_status();
// Temporarily enable authenticated service AP without erasing credentials.
void device_request_service_ap();

// Monotonic timestamp of last successful SNTP sync; -1 until the first sync.
int64_t device_last_time_sync_ms();
