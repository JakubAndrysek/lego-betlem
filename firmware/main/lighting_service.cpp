#include "safe_json.h"
#include "lighting_service.h"
#include "lighting_core.h"
#include "lighting_pwm.h"
#include "device_settings.h"
#include "board_pins.h"
#include "esp_timer.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <sys/time.h>
namespace {
LightingConfig config;
LightPreview preview;
SemaphoreHandle_t mutex;
int levels[LIGHT_COUNT]{};
bool valid_clock = false, scheduled = false;
class Guard {
public:
    Guard() {
        xSemaphoreTake(mutex, portMAX_DELAY);
    }
    ~Guard() {
        xSemaphoreGive(mutex);
    }
};
int64_t milliseconds() {
    return esp_timer_get_time() / 1000;
}
void update() {
    const int64_t now = milliseconds();
    timeval wall{};
    gettimeofday(&wall, nullptr);
    valid_clock = device_last_time_sync_ms() >= 0 && wall.tv_sec >= 1735689600;
    tm local{};
    time_t utc = wall.tv_sec;
    localtime_r(&utc, &local);
    const int second = local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec;
    scheduled = valid_clock && lighting_schedule_active(config, second);
    for (int i = 0; i < LIGHT_COUNT; i++)
        levels[i] = preview.level(config, i, valid_clock, second, now, int(wall.tv_usec / 1000));
    lighting_pwm_write(config, levels);
}
void task(void *) {
    TickType_t last = xTaskGetTickCount();
    while (true) {
        {
            Guard guard;
            update();
        }
        vTaskDelayUntil(&last, pdMS_TO_TICKS(20));
    }
}
cJSON *read_json(httpd_req_t *r) {
    if (r->content_len <= 0 || r->content_len > 16000)
        return nullptr;
    std::string data(r->content_len, '\0');
    size_t n = 0;
    while (n < data.size()) {
        int got = httpd_req_recv(r, data.data() + n, data.size() - n);
        if (got <= 0)
            return nullptr;
        n += got;
    }
    return safe_json_parse(data.data(), data.size(), 16000);
}
esp_err_t reply(httpd_req_t *r, cJSON *j) {
    char *text = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!text)
        return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "out of memory");
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    esp_err_t result = httpd_resp_sendstr(r, text);
    cJSON_free(text);
    return result;
}
bool integer(cJSON *j, const char *key, int low, int high, int &out) {
    auto *v = cJSON_GetObjectItemCaseSensitive(j, key);
    if (!cJSON_IsNumber(v) || !std::isfinite(v->valuedouble) || std::floor(v->valuedouble) != v->valuedouble
        || v->valuedouble < low || v->valuedouble > high)
        return false;
    out = int(v->valuedouble);
    return true;
}
cJSON *config_json() {
    auto *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "version", config.version);
    cJSON_AddBoolToObject(j, "enabled", config.enabled);
    cJSON_AddNumberToObject(j, "start_minute", config.start_minute);
    cJSON_AddNumberToObject(j, "end_minute", config.end_minute);
    auto *pins = cJSON_AddArrayToObject(j, "allowed_pins");
    for (int pin : LIGHT_PINS)
        cJSON_AddItemToArray(pins, cJSON_CreateNumber(pin));
    auto *channels = cJSON_AddArrayToObject(j, "channels");
    for (int i = 0; i < LIGHT_COUNT; i++) {
        const auto &l = config.channels[i];
        auto *item = cJSON_CreateObject();
        cJSON_AddItemToArray(channels, item);
        cJSON_AddNumberToObject(item, "id", i);
        cJSON_AddStringToObject(item, "name", l.name);
        cJSON_AddNumberToObject(item, "pin", l.pin);
        cJSON_AddBoolToObject(item, "enabled", l.enabled);
        cJSON_AddStringToObject(item, "effect", light_effect_name(l.effect));
#define ADD_LIGHT_VALUE(key) cJSON_AddNumberToObject(item, #key, l.key)
        ADD_LIGHT_VALUE(brightness);
        ADD_LIGHT_VALUE(min_brightness);
        ADD_LIGHT_VALUE(period_ms);
        ADD_LIGHT_VALUE(on_ms);
        ADD_LIGHT_VALUE(off_ms);
        ADD_LIGHT_VALUE(delay_s);
        ADD_LIGHT_VALUE(early_off_s);
        ADD_LIGHT_VALUE(fade_in_s);
        ADD_LIGHT_VALUE(fade_out_s);
#undef ADD_LIGHT_VALUE
    }
    return j;
}
bool parse_config(cJSON *j, LightingConfig &out) {
    int version = 0;
    auto *enabled = cJSON_GetObjectItemCaseSensitive(j, "enabled");
    if (!integer(j, "version", 1, 1, version) || !cJSON_IsBool(enabled)
        || !integer(j, "start_minute", 0, 1439, out.start_minute)
        || !integer(j, "end_minute", 0, 1439, out.end_minute))
        return false;
    out.version = version;
    out.enabled = cJSON_IsTrue(enabled);
    auto *channels = cJSON_GetObjectItemCaseSensitive(j, "channels");
    if (!cJSON_IsArray(channels) || cJSON_GetArraySize(channels) != LIGHT_COUNT)
        return false;
    for (int i = 0; i < LIGHT_COUNT; i++) {
        auto *item = cJSON_GetArrayItem(channels, i);
        auto &l = out.channels[i];
        int id = 0;
        auto *name = cJSON_GetObjectItemCaseSensitive(item, "name"),
             *effect = cJSON_GetObjectItemCaseSensitive(item, "effect"),
             *on = cJSON_GetObjectItemCaseSensitive(item, "enabled");
        if (!integer(item, "id", i, i, id) || !cJSON_IsString(name)
            || std::strlen(name->valuestring) >= sizeof(l.name) || !cJSON_IsString(effect)
            || !parse_light_effect(effect->valuestring, l.effect) || !cJSON_IsBool(on))
            return false;
        std::snprintf(l.name, sizeof(l.name), "%s", name->valuestring);
        l.enabled = cJSON_IsTrue(on);
        if (!integer(item, "pin", 0, 48, l.pin) || !integer(item, "brightness", 0, 100, l.brightness)
            || !integer(item, "min_brightness", 0, 100, l.min_brightness)
            || !integer(item, "period_ms", 200, 60000, l.period_ms)
            || !integer(item, "on_ms", 100, 60000, l.on_ms) || !integer(item, "off_ms", 100, 60000, l.off_ms)
            || !integer(item, "delay_s", 0, 86399, l.delay_s)
            || !integer(item, "early_off_s", 0, 86399, l.early_off_s)
            || !integer(item, "fade_in_s", 0, 3600, l.fade_in_s)
            || !integer(item, "fade_out_s", 0, 3600, l.fade_out_s))
            return false;
    }
    return valid_lighting_config(out);
}
esp_err_t get_config(httpd_req_t *r) {
    if (!device_authorized(r))
        return ESP_OK;
    cJSON *json;
    {
        Guard guard;
        json = config_json();
    }
    return reply(r, json);
}
esp_err_t put_config(httpd_req_t *r) {
    if (!device_authorized(r, true))
        return ESP_OK;
    auto *json = read_json(r);
    LightingConfig next{};
    bool valid = json && parse_config(json, next);
    cJSON_Delete(json);
    if (!valid)
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "invalid lighting configuration");
    esp_err_t result;
    cJSON *response = nullptr;
    {
        Guard guard;
        nvs_handle_t h;
        result = nvs_open("lighting", NVS_READWRITE, &h);
        if (result == ESP_OK) {
            result = nvs_set_blob(h, "config", &next, sizeof(next));
            if (result == ESP_OK)
                result = nvs_commit(h);
            nvs_close(h);
        }
        if (result == ESP_OK) {
            // Turn old mappings off before assigning the next layout.
            int off[LIGHT_COUNT]{};
            lighting_pwm_write(config, off);
            config = next;
            preview.stop();
            update();
            response = config_json();
        }
    }
    if (result != ESP_OK)
        return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "lighting NVS commit failed");
    return reply(r, response);
}
esp_err_t start_preview(httpd_req_t *r) {
    if (!device_authorized(r, true))
        return ESP_OK;
    auto *json = read_json(r);
    int id = -2, seconds = 0;
    bool ok = json && integer(json, "channel_id", -1, LIGHT_COUNT - 1, id)
              && integer(json, "duration_s", 1, 60, seconds);
    cJSON_Delete(json);
    if (ok) {
        Guard guard;
        ok = preview.start(config, id, seconds, milliseconds());
        if (ok)
            update();
    }
    if (!ok)
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "invalid lighting preview");
    auto *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    return reply(r, out);
}
esp_err_t stop_preview(httpd_req_t *r) {
    if (!device_authorized(r, true))
        return ESP_OK;
    {
        Guard guard;
        preview.stop();
        update();
    }
    auto *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    return reply(r, out);
}
}
void lighting_init() {
    for (int pin : LIGHT_PINS)
        ESP_ERROR_CHECK(pin != MEGA_RELAY_PIN && pin != RESERVED_RELAY_PIN && pin != RGB_LED_PIN
                                && pin != BOOT_BUTTON_PIN
                            ? ESP_OK
                            : ESP_ERR_INVALID_ARG);
    config = default_lighting_config();
    nvs_handle_t h;
    esp_err_t error = nvs_open("lighting", NVS_READONLY, &h);
    if (error == ESP_OK) {
        LightingConfig loaded{};
        size_t size = sizeof(loaded);
        error = nvs_get_blob(h, "config", &loaded, &size);
        nvs_close(h);
        if (error == ESP_OK && size == sizeof(loaded) && valid_lighting_config(loaded))
            config = loaded;
        else
            ESP_ERROR_CHECK(error == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : ESP_FAIL);
    } else
        ESP_ERROR_CHECK(error == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : error);
    mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(mutex ? ESP_OK : ESP_ERR_NO_MEM);
    lighting_pwm_init();
    if (xTaskCreate(task, "lighting", 4096, nullptr, 5, nullptr) != pdPASS)
        ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
}
void lighting_register_routes(httpd_handle_t server) {
    const httpd_uri_t routes[] = {{"/api/lights", HTTP_GET, get_config, nullptr},
                                  {"/api/lights", HTTP_PUT, put_config, nullptr},
                                  {"/api/lights/preview", HTTP_POST, start_preview, nullptr},
                                  {"/api/lights/preview/stop", HTTP_POST, stop_preview, nullptr}};
    for (const auto &r : routes)
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &r));
}
void lighting_add_status(cJSON *status) {
    auto *j = cJSON_AddObjectToObject(status, "lighting");
    Guard guard;
    cJSON_AddBoolToObject(j, "enabled", config.enabled);
    cJSON_AddBoolToObject(j, "clock_valid", valid_clock);
    cJSON_AddBoolToObject(j, "schedule_active", scheduled);
    const int64_t now = milliseconds();
    cJSON_AddNumberToObject(j, "preview_remaining_s", preview.remaining_s(now));
    cJSON_AddNumberToObject(j, "preview_channel", preview.selected(now));
    auto *list = cJSON_AddArrayToObject(j, "channels");
    for (int i = 0; i < LIGHT_COUNT; i++) {
        auto *l = cJSON_CreateObject();
        cJSON_AddItemToArray(list, l);
        cJSON_AddNumberToObject(l, "id", i);
        cJSON_AddNumberToObject(l, "pin", config.channels[i].pin);
        cJSON_AddNumberToObject(l, "brightness", levels[i]);
    }
}
