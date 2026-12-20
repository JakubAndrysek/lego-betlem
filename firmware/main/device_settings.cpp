#include "device_settings.h"
#include "auth_policy.h"
#include "wifi_ap_policy.h"
#include "safe_json.h"
#include "web_transport.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "clock_core.h"
#include <atomic>
#include "settings_core.h"
#include "password_kdf.h"
#include "provisioning_secret.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <ctime>
#include "cJSON.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "psa/crypto.h"
#include "prepared_hmac.h"
#include "mbedtls/platform_util.h"
namespace {
constexpr uint32_t VERSION = 2, HARDWARE_ITERATIONS = 6000, SIMULATION_ITERATIONS = 1000;
struct Progress {
    unsigned char identity[32];
    uint64_t high_id;
    bool baselined;
};
struct Stored {
    uint32_t version, revision, bank_epoch, password_iterations;
    int mode;
    bool wifi_open, production_armed;
    char ssid[33], wifi_password[64], ap_password[64], mock_url[256], token[65];
    unsigned char salt[16], password_hash[32];
    Progress progress[4];
};
struct Envelope {
    uint32_t version;
    unsigned char nonce[12], ciphertext[sizeof(Stored) + 16];
};
Stored stored{};
unsigned char storage_key[32];
SemaphoreHandle_t settings_mutex;
SemaphoreHandle_t ap_transition_mutex;
class SettingsGuard {
public:
    SettingsGuard() {
        xSemaphoreTake(settings_mutex, portMAX_DELAY);
    }
    ~SettingsGuard() {
        xSemaphoreGive(settings_mutex);
    }
};
class ApTransitionGuard {
public:
    ApTransitionGuard() {
        xSemaphoreTake(ap_transition_mutex, portMAX_DELAY);
    }
    ~ApTransitionGuard() {
        xSemaphoreGive(ap_transition_mutex);
    }
};
std::string session, csrf;
SessionLifetime session_lifetime;
LoginLimiter login_limiter;
bool connected = false, ap_active = false;
std::atomic<int64_t> last_time_sync_ms{-1};
void time_synchronized(struct timeval *) {
    last_time_sync_ms.store(esp_timer_get_time() / 1000);
    ESP_LOGI("clock", "Time synchronized by SNTP (Europe/Prague)");
}
char ip_address[24] = "";
int64_t disconnected_since = 0;
WifiApPolicy ap_policy;
static int64_t milliseconds() {
    return esp_timer_get_time() / 1000;
}
std::string hex(const unsigned char *bytes, size_t n) {
    static const char d[] = "0123456789abcdef";
    std::string result(n * 2, '0');
    for (size_t i = 0; i < n; i++) {
        result[i * 2] = d[bytes[i] >> 4];
        result[i * 2 + 1] = d[bytes[i] & 15];
    }
    return result;
}
std::string random_text(size_t n) {
    std::array<unsigned char, 32> b{};
    esp_fill_random(b.data(), n);
    return hex(b.data(), n);
}
class PsaSha256 {
    psa_hash_operation_t operation = PSA_HASH_OPERATION_INIT;

public:
    ~PsaSha256() {
        psa_hash_abort(&operation);
    }
    PsaSha256() = default;
    PsaSha256(const PsaSha256 &) = delete;
    PsaSha256 &operator=(const PsaSha256 &) = delete;
    bool start() {
        psa_hash_abort(&operation);
        return psa_hash_setup(&operation, PSA_ALG_SHA_256) == PSA_SUCCESS;
    }
    bool clone(const PsaSha256 &other) {
        psa_hash_abort(&operation);
        return psa_hash_clone(&other.operation, &operation) == PSA_SUCCESS;
    }
    bool update(const unsigned char *p, size_t n) {
        return psa_hash_update(&operation, p, n) == PSA_SUCCESS;
    }
    bool finish(unsigned char *out) {
        size_t n = 0;
        return psa_hash_finish(&operation, out, 32, &n) == PSA_SUCCESS && n == 32;
    }
    static void wipe(unsigned char *p, size_t n) {
        mbedtls_platform_zeroize(p, n);
    }
};
bool password_hash(const std::string &password, const unsigned char *salt, uint32_t iterations,
                   unsigned char *output) {
    PreparedHmac256<PsaSha256> hmac;
    if (!hmac.init(reinterpret_cast<const unsigned char *>(password.data()), password.size()))
        return false;
    int64_t last_yield = esp_timer_get_time();
    return pbkdf2_sha256_32(
        salt, 16, iterations,
        [&](const unsigned char *input, size_t length, unsigned char *out) {
            return hmac.compute(input, length, out);
        },
        [&]() {
            // A tick is 10 ms. Sleeping every 128 rounds added ~4.7 seconds.
            // Yield based on elapsed work time, independently of hash speed.
            if (esp_timer_get_time() - last_yield >= 20000) {
                vTaskDelay(1);
                last_yield = esp_timer_get_time();
            }
        },
        output);
}

bool aead(bool encrypt, const Envelope &input, Envelope &output, Stored &plain) {
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_id_t key = 0;
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_ENCRYPT | PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&attr, PSA_ALG_GCM);
    psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attr, 256);
    psa_status_t e = psa_import_key(&attr, storage_key, sizeof(storage_key), &key);
    size_t length = 0;
    static const unsigned char aad[] = "betlem-settings-v2";
    if (e == PSA_SUCCESS) {
        if (encrypt)
            e = psa_aead_encrypt(key, PSA_ALG_GCM, output.nonce, sizeof(output.nonce), aad, sizeof(aad) - 1,
                                 reinterpret_cast<const unsigned char *>(&plain), sizeof(plain),
                                 output.ciphertext, sizeof(output.ciphertext), &length);
        else
            e = psa_aead_decrypt(key, PSA_ALG_GCM, input.nonce, sizeof(input.nonce), aad, sizeof(aad) - 1,
                                 input.ciphertext, sizeof(input.ciphertext),
                                 reinterpret_cast<unsigned char *>(&plain), sizeof(plain), &length);
    }
    if (key)
        psa_destroy_key(key);
    psa_reset_key_attributes(&attr);
    return e == PSA_SUCCESS && length == (encrypt ? sizeof(output.ciphertext) : sizeof(plain));
}
esp_err_t persist(const Stored &next) {
    Envelope envelope{};
    envelope.version = VERSION;
    esp_fill_random(envelope.nonce, sizeof(envelope.nonce));
    Stored plaintext = next;
    const bool encrypted = aead(true, envelope, envelope, plaintext);
    mbedtls_platform_zeroize(&plaintext, sizeof(plaintext));
    if (!encrypted)
        return ESP_FAIL;
    nvs_handle_t h;
    esp_err_t e = nvs_open("settings", NVS_READWRITE, &h);
    if (e != ESP_OK)
        return e;
    e = nvs_set_blob(h, "protected", &envelope, sizeof(envelope));
    if (e == ESP_OK)
        e = nvs_commit(h);
    nvs_close(h);
    return e;
}
bool bounded_strings(const Stored &s) {
    return std::memchr(s.ssid, 0, sizeof(s.ssid)) && std::memchr(s.wifi_password, 0, sizeof(s.wifi_password))
           && std::memchr(s.ap_password, 0, sizeof(s.ap_password))
           && std::memchr(s.mock_url, 0, sizeof(s.mock_url)) && std::memchr(s.token, 0, sizeof(s.token));
}
void load() {
    ESP_ERROR_CHECK(psa_crypto_init() == PSA_SUCCESS ? ESP_OK : ESP_FAIL);
    nvs_handle_t h;
    ESP_ERROR_CHECK(nvs_open("settings", NVS_READWRITE, &h));
    Envelope envelope{};
    size_t size = sizeof(envelope);
    esp_err_t state_error = nvs_get_blob(h, "protected", &envelope, &size);
    size_t key_size = sizeof(storage_key);
    esp_err_t key_error = nvs_get_blob(h, "master_key", storage_key, &key_size);
    if (state_error != ESP_ERR_NVS_NOT_FOUND) {
        ESP_ERROR_CHECK(state_error);
        ESP_ERROR_CHECK(key_error);
        ESP_ERROR_CHECK(size == sizeof(envelope) && key_size == sizeof(storage_key)
                                && envelope.version == VERSION
                            ? ESP_OK
                            : ESP_FAIL);
        Envelope unused{};
        ESP_ERROR_CHECK(aead(false, envelope, unused, stored) ? ESP_OK : ESP_FAIL);
        ESP_ERROR_CHECK(stored.version == VERSION && stored.password_iterations >= 1000
                                && stored.password_iterations <= 60000 && bounded_strings(stored)
                            ? ESP_OK
                            : ESP_FAIL);
        // Delete the obsolete fast password verifier. Never reset a user's
        // credentials merely because a different firmware was installed.
        const esp_err_t obsolete = nvs_erase_key(h, "setup_stamp");
        ESP_ERROR_CHECK(obsolete == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : obsolete);
        if (obsolete == ESP_OK)
            ESP_ERROR_CHECK(nvs_commit(h));
        nvs_close(h);
        return;
    }
    if (key_error == ESP_ERR_NVS_NOT_FOUND) {
        esp_fill_random(storage_key, sizeof(storage_key));
        ESP_ERROR_CHECK(nvs_set_blob(h, "master_key", storage_key, sizeof(storage_key)));
        ESP_ERROR_CHECK(nvs_commit(h));
    } else {
        ESP_ERROR_CHECK(key_error);
        ESP_ERROR_CHECK(key_size == sizeof(storage_key) ? ESP_OK : ESP_FAIL);
    }
    nvs_close(h);
    stored.version = VERSION;
    stored.revision = 1;
    stored.bank_epoch = 1;
    stored.password_iterations = std::strlen(CONFIG_BETLEM_SIMULATION_BOOTSTRAP_PASSWORD)
                                     ? SIMULATION_ITERATIONS
                                     : HARDWARE_ITERATIONS;
    std::string bootstrap = BETLEM_SETUP_PASSWORD;
    if (std::strlen(CONFIG_BETLEM_SIMULATION_BOOTSTRAP_PASSWORD))
        ESP_LOGW("settings", "PUBLIC SIMULATION bootstrap credentials enabled; do not deploy this build");
    ESP_ERROR_CHECK(valid_admin_password(bootstrap) && bootstrap.size() <= 63 ? ESP_OK : ESP_ERR_INVALID_ARG);
    std::snprintf(stored.ap_password, sizeof(stored.ap_password), "%s", bootstrap.c_str());
    esp_fill_random(stored.salt, sizeof(stored.salt));
    ESP_ERROR_CHECK(password_hash(bootstrap, stored.salt, stored.password_iterations, stored.password_hash)
                        ? ESP_OK
                        : ESP_FAIL);
    std::snprintf(stored.ssid, sizeof(stored.ssid), "%s", CONFIG_BETLEM_WIFI_SSID);
    std::snprintf(stored.wifi_password, sizeof(stored.wifi_password), "%s", CONFIG_BETLEM_WIFI_PASSWORD);
    stored.wifi_open = stored.ssid[0] && stored.wifi_password[0] == 0;
    std::snprintf(stored.mock_url, sizeof(stored.mock_url), "%s", CONFIG_BETLEM_MOCK_URL);
    stored.mode = stored.mock_url[0] ? int(BankMode::Mock) : int(BankMode::Disabled);
    ESP_ERROR_CHECK(persist(stored));
    ESP_LOGI("settings", "Setup credentials initialized from firmware; password is never logged");
}
std::array<unsigned char, 32> identity(const Stored &s) {
    std::string material = std::to_string(s.mode) + ":"
                           + (s.mode == int(BankMode::Mock) ? std::string(s.mock_url) : std::string(s.token));
    std::array<unsigned char, 32> result{};
    size_t n = 0;
    ESP_ERROR_CHECK(psa_hash_compute(PSA_ALG_SHA_256,
                                     reinterpret_cast<const unsigned char *>(material.data()),
                                     material.size(), result.data(), result.size(), &n)
                                == PSA_SUCCESS
                            && n == 32
                        ? ESP_OK
                        : ESP_FAIL);
    return result;
}
Progress *progress(Stored &s, bool create) {
    auto id = identity(s);
    for (auto &p : s.progress)
        if (std::memcmp(p.identity, id.data(), 32) == 0)
            return &p;
    if (!create)
        return nullptr;
    auto *p = &s.progress[0];
    for (auto &candidate : s.progress)
        if (std::all_of(std::begin(candidate.identity), std::end(candidate.identity),
                        [](unsigned char value) { return value == 0; })
            && candidate.high_id == 0) {
            p = &candidate;
            break;
        }
    *p = Progress{};
    std::memcpy(p->identity, id.data(), 32);
    return p;
}
std::string header(httpd_req_t *r, const char *name) {
    size_t length = httpd_req_get_hdr_value_len(r, name);
    if (!length || length > 8192)
        return {};
    std::string value(length + 1, '\0');
    if (httpd_req_get_hdr_value_str(r, name, value.data(), value.size()) != ESP_OK)
        return {};
    value.resize(length);
    return value;
}
bool same_origin(httpd_req_t *r) {
    auto origin = header(r, "Origin");
    if (origin.empty())
        return header(r, "Sec-Fetch-Site") != "cross-site";
    auto host = header(r, "Host");
    return !host.empty() && (origin == "http://" + host || origin == "https://" + host);
}
bool session_ok(httpd_req_t *r) {
    if (session.empty() || !session_lifetime.valid(milliseconds())) {
        session.clear();
        csrf.clear();
        session_lifetime.clear();
        return false;
    }
    const std::string cookie = header(r, "Cookie");
    size_t start = 0;
    while (start < cookie.size()) {
        while (start < cookie.size() && (cookie[start] == ' ' || cookie[start] == ';'))
            start++;
        auto end = cookie.find(';', start);
        if (end == std::string::npos)
            end = cookie.size();
        auto pair = cookie.substr(start, end - start);
        if (pair.rfind("betlem_session=", 0) == 0 && secure_equal(pair.substr(15), session)) {
            return true;
        }
        start = end + 1;
    }
    return false;
}
esp_err_t json(httpd_req_t *r, cJSON *j) {
    char *text = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (!text)
        return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "allocation failed");
    web_security_headers(r);
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    esp_err_t result = httpd_resp_sendstr(r, text);
    cJSON_free(text);
    return result;
}
cJSON *body(httpd_req_t *r) {
    if (r->content_len <= 0 || r->content_len > 4096
        || header(r, "Content-Type").find("application/json") != 0)
        return nullptr;
    std::string s(r->content_len, '\0');
    size_t n = 0;
    while (n < s.size()) {
        int count = httpd_req_recv(r, s.data() + n, s.size() - n);
        if (count <= 0)
            return nullptr;
        n += count;
    }
    return safe_json_parse(s.data(), s.size(), 4096);
}
bool string_field(cJSON *j, const char *name, std::string &out, size_t maximum) {
    auto *v = cJSON_GetObjectItemCaseSensitive(j, name);
    if (!v)
        return true;
    if (!cJSON_IsString(v) || std::strlen(v->valuestring) > maximum)
        return false;
    out = v->valuestring;
    return true;
}
bool bool_field(cJSON *j, const char *name, bool &out) {
    auto *v = cJSON_GetObjectItemCaseSensitive(j, name);
    if (!v)
        return true;
    if (!cJSON_IsBool(v))
        return false;
    out = cJSON_IsTrue(v);
    return true;
}
esp_err_t auth_status(httpd_req_t *r) {
    auto *j = cJSON_CreateObject();
    {
        SettingsGuard g;
        bool ok = session_ok(r);
        cJSON_AddBoolToObject(j, "authenticated", ok);
        if (ok)
            cJSON_AddStringToObject(j, "csrf", csrf.c_str());
    }
    return json(r, j);
}
std::string login_peer(httpd_req_t *r) {
    sockaddr_storage address{};
    socklen_t length = sizeof(address);
    char text[INET6_ADDRSTRLEN]{};
    if (getpeername(httpd_req_to_sockfd(r), reinterpret_cast<sockaddr *>(&address), &length) != 0
        || (address.ss_family != AF_INET && address.ss_family != AF_INET6))
        return "unknown";
    const void *ip = address.ss_family == AF_INET
                         ? static_cast<const void *>(&reinterpret_cast<sockaddr_in *>(&address)->sin_addr)
                         : static_cast<const void *>(&reinterpret_cast<sockaddr_in6 *>(&address)->sin6_addr);
    return inet_ntop(address.ss_family, ip, text, sizeof(text)) ? text : "unknown";
}
esp_err_t login(httpd_req_t *r) {
    web_security_headers(r);
    if (!same_origin(r))
        return httpd_resp_send_err(r, HTTPD_403_FORBIDDEN, "origin rejected");
    const std::string peer = login_peer(r);
    bool allowed;
    {
        SettingsGuard g;
        allowed = login_limiter.take(peer, milliseconds());
    }
    if (!allowed) {
        httpd_resp_set_status(r, "429 Too Many Requests");
        web_security_headers(r);
        httpd_resp_set_hdr(r, "Retry-After", "60");
        return httpd_resp_sendstr(r, "retry later");
    }
    cJSON *j = body(r);
    std::string pw;
    bool valid = j && string_field(j, "password", pw, 96) && !pw.empty();
    cJSON_Delete(j);
    if (!valid)
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "password required");
    std::string token, cookie;
    std::array<unsigned char, 16> salt{};
    std::array<unsigned char, 32> expected{};
    uint32_t iterations = 0;
    {
        SettingsGuard g;
        std::memcpy(salt.data(), stored.salt, salt.size());
        std::memcpy(expected.data(), stored.password_hash, expected.size());
        iterations = stored.password_iterations;
    }
    const int64_t started = milliseconds();
    unsigned char hash[32]{};
    bool ok = password_hash(pw, salt.data(), iterations, hash)
              && secure_equal(std::string(reinterpret_cast<char *>(hash), 32),
                              std::string(reinterpret_cast<const char *>(expected.data()), 32));
    ESP_LOGI("auth", "Password verification completed in %lld ms", (long long)(milliseconds() - started));
    const uint32_t target = std::strlen(CONFIG_BETLEM_SIMULATION_BOOTSTRAP_PASSWORD) ? SIMULATION_ITERATIONS
                                                                                     : HARDWARE_ITERATIONS;
    std::array<unsigned char, 16> new_salt{};
    std::array<unsigned char, 32> new_hash{};
    const bool migrate = ok && iterations != target;
    if (migrate) {
        esp_fill_random(new_salt.data(), new_salt.size());
        if (!password_hash(pw, new_salt.data(), target, new_hash.data()))
            return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "password hash failed");
    }
    esp_err_t migration_error = ESP_OK;
    // Network events, status LED and BOOT remain responsive during hashing.
    {
        SettingsGuard g;
        ok = ok && iterations == stored.password_iterations
             && std::memcmp(salt.data(), stored.salt, salt.size()) == 0
             && secure_equal(std::string(reinterpret_cast<const char *>(expected.data()), 32),
                             std::string(reinterpret_cast<const char *>(stored.password_hash), 32));
        if (ok && migrate) {
            Stored next = stored;
            next.password_iterations = target;
            std::memcpy(next.salt, new_salt.data(), new_salt.size());
            std::memcpy(next.password_hash, new_hash.data(), new_hash.size());
            migration_error = persist(next);
            if (migration_error == ESP_OK)
                stored = next;
            else
                ok = false;
        }
        if (ok) {
            login_limiter.success(peer);
            session = random_text(32);
            csrf = random_text(16);
            session_lifetime.start(milliseconds());
            token = csrf;
            cookie = "betlem_session=" + session
                     + std::string("; HttpOnly; SameSite=Strict; Path=/; Max-Age=1800")
                     + (web_uses_tls() ? "; Secure" : "");
        }
    }
    if (migration_error != ESP_OK)
        return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "NVS commit failed");
    if (!ok) {
        httpd_resp_set_status(r, "401 Unauthorized");
        return httpd_resp_sendstr(r, "invalid password");
    }
    httpd_resp_set_hdr(r, "Set-Cookie", cookie.c_str());
    auto *out = cJSON_CreateObject();
    cJSON_AddStringToObject(out, "csrf", token.c_str());
    return json(r, out);
}
esp_err_t logout(httpd_req_t *r) {
    if (!device_authorized(r, true))
        return ESP_OK;
    {
        SettingsGuard g;
        session.clear();
        csrf.clear();
        session_lifetime.clear();
    }
    httpd_resp_set_hdr(r, "Set-Cookie", "betlem_session=; HttpOnly; SameSite=Strict; Path=/; Max-Age=0");
    return httpd_resp_sendstr(r, "{\"ok\":true}");
}
esp_err_t get_settings(httpd_req_t *r) {
    if (!device_authorized(r))
        return ESP_OK;
    const DeviceSettings settings = device_settings_snapshot();
    const DeviceNetworkStatus network = device_network_status();
    auto *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "simulation_build",
                          std::strlen(CONFIG_BETLEM_SIMULATION_BOOTSTRAP_PASSWORD) > 0);
    cJSON_AddStringToObject(j, "wifi_ssid", settings.wifi_ssid.c_str());
    cJSON_AddBoolToObject(j, "wifi_open", settings.wifi_open);
    cJSON_AddBoolToObject(j, "wifi_password_set", !settings.wifi_password.empty());
    cJSON_AddBoolToObject(j, "ap_password_set", !settings.ap_password.empty());
    cJSON_AddStringToObject(j, "bank_mode",
                            settings.bank_mode == BankMode::Production ? "production"
                            : settings.bank_mode == BankMode::Mock     ? "mock"
                                                                       : "disabled");
    cJSON_AddStringToObject(j, "mock_url", settings.mock_url.c_str());
    cJSON_AddBoolToObject(j, "bank_token_set", !settings.bank_token.empty());
    cJSON_AddBoolToObject(j, "production_armed", settings.production_armed);
    cJSON_AddBoolToObject(j, "wifi_connected", network.connected);
    cJSON_AddBoolToObject(j, "ap_active", network.ap_active);
    cJSON_AddNumberToObject(j, "ap_remaining_s", network.ap_remaining_s);
    cJSON_AddBoolToObject(j, "ap_client_connected", network.ap_client_connected);
    cJSON_AddStringToObject(j, "ip", network.ip.c_str());
    return json(r, j);
}
esp_err_t put_settings(httpd_req_t *r) {
    if (!device_authorized(r, true))
        return ESP_OK;
    cJSON *j = body(r);
    if (!j)
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "invalid JSON");
    Stored next;
    {
        SettingsGuard g;
        next = stored;
    }
    std::string ssid = next.ssid, wifi_pw, ap_pw, token, mock = next.mock_url, new_password, mode;
    bool clear_token = false, clear_wifi = false, open = next.wifi_open, armed = next.production_armed;
    bool ok = string_field(j, "wifi_ssid", ssid, 32) && string_field(j, "wifi_password", wifi_pw, 63)
              && string_field(j, "ap_password", ap_pw, 63) && string_field(j, "bank_token", token, 64)
              && string_field(j, "mock_url", mock, 255)
              && string_field(j, "new_admin_password", new_password, 96)
              && string_field(j, "bank_mode", mode, 16) && bool_field(j, "clear_bank_token", clear_token)
              && bool_field(j, "clear_wifi_password", clear_wifi) && bool_field(j, "wifi_open", open)
              && bool_field(j, "production_armed", armed);
    const bool extend_ap = cJSON_GetObjectItemCaseSensitive(j, "wifi_ssid")
                           || cJSON_GetObjectItemCaseSensitive(j, "wifi_password")
                           || cJSON_GetObjectItemCaseSensitive(j, "wifi_open")
                           || cJSON_GetObjectItemCaseSensitive(j, "ap_password")
                           || cJSON_GetObjectItemCaseSensitive(j, "clear_wifi_password");
    cJSON_Delete(j);
    if (!ok)
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "invalid settings fields");
    if (!wifi_pw.empty())
        std::snprintf(next.wifi_password, sizeof(next.wifi_password), "%s", wifi_pw.c_str());
    if (clear_wifi || open)
        next.wifi_password[0] = 0;
    if (ssid.empty())
        next.wifi_password[0] = 0;
    if (!token.empty())
        std::snprintf(next.token, sizeof(next.token), "%s", token.c_str());
    if (clear_token)
        next.token[0] = 0;
    if (!ap_pw.empty())
        std::snprintf(next.ap_password, sizeof(next.ap_password), "%s", ap_pw.c_str());
    int selected = mode.empty()           ? next.mode
                   : mode == "disabled"   ? 0
                   : mode == "mock"       ? 1
                   : mode == "production" ? 2
                                          : -1;
    if (!valid_wifi(ssid, next.wifi_password, open)
        || (!new_password.empty() && !valid_admin_password(new_password))
        || (!ap_pw.empty() && (ap_pw.size() < 12 || ap_pw.size() > 63)) || !valid_mock_url(mock)
        || selected < 0 || (!token.empty() && !valid_bank_token(token))
        || (selected == 2 && (!valid_bank_token(next.token) || !armed)) || (selected == 1 && mock.empty()))
        return httpd_resp_send_err(
            r, HTTPD_400_BAD_REQUEST,
            "invalid Wi-Fi, password, token or bank mode; production requires explicit arming");
    std::snprintf(next.ssid, sizeof(next.ssid), "%s", ssid.c_str());
    std::snprintf(next.mock_url, sizeof(next.mock_url), "%s", mock.c_str());
    next.wifi_open = open;
    next.mode = selected;
    next.production_armed = armed;
    if (!new_password.empty()) {
        esp_fill_random(next.salt, sizeof(next.salt));
        if (!password_hash(new_password, next.salt, next.password_iterations, next.password_hash))
            return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "password hash failed");
    }
    esp_err_t error;
    {
        ApTransitionGuard transition;
        SettingsGuard g;
        bool bank_changed = stored.mode != next.mode || std::strcmp(stored.token, next.token)
                            || std::strcmp(stored.mock_url, next.mock_url)
                            || stored.production_armed != next.production_armed;
        // Copy progress that may have advanced while password hashing was in flight.
        std::memcpy(next.progress, stored.progress, sizeof(next.progress));
        next.revision = stored.revision + 1;
        next.bank_epoch = stored.bank_epoch + (bank_changed ? 1 : 0);
        error = persist(next);
        if (error == ESP_OK) {
            stored = next;
            if (extend_ap)
                ap_policy.extend(milliseconds());
            if (!new_password.empty()) {
                session.clear();
                csrf.clear();
                session_lifetime.clear();
            }
        }
    }
    if (error != ESP_OK)
        return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "settings commit failed");
    auto *out = cJSON_CreateObject();
    cJSON_AddBoolToObject(out, "ok", true);
    cJSON_AddBoolToObject(out, "relogin_required", !new_password.empty());
    return json(r, out);
}
void wifi_event(void *, esp_event_base_t base, int32_t event, void *data) {
    if (base == WIFI_EVENT
        && (event == WIFI_EVENT_AP_STACONNECTED || event == WIFI_EVENT_AP_STADISCONNECTED)) {
        // Events never take the transition lock: the driver can post them while
        // changing modes. Joining/leaving refreshes the phone's setup grace.
        SettingsGuard g;
        ap_policy.extend(milliseconds());
    }
    if (base == WIFI_EVENT && event == WIFI_EVENT_STA_DISCONNECTED) {
        SettingsGuard g;
        connected = false;
        ap_policy.station_disconnected();
        if (!disconnected_since)
            disconnected_since = milliseconds();
        ip_address[0] = 0;
    }
    if (base == IP_EVENT && event == IP_EVENT_STA_GOT_IP) {
        auto *ip = (ip_event_got_ip_t *)data;
        char address[sizeof(ip_address)];
        std::snprintf(address, sizeof(address), IPSTR, IP2STR(&ip->ip_info.ip));
        {
            SettingsGuard g;
            connected = true;
            ap_policy.station_connected(milliseconds());
            disconnected_since = 0;
            std::strcpy(ip_address, address);
        }
        ESP_LOGI("wifi", "Web: %s://%s", web_scheme(), address);
    }
}
void wifi_manager(void *) {
    std::string previous_ssid, previous_password, previous_ap;
    bool initialized = false;
    int64_t retry = 0;
    while (true) {
        DeviceSettings s = device_settings_snapshot();
        bool changed = !initialized || s.wifi_ssid != previous_ssid || s.wifi_password != previous_password
                       || s.ap_password != previous_ap;
        if (changed) {
            if (initialized)
                ESP_ERROR_CHECK(esp_wifi_stop());
            {
                SettingsGuard g;
                connected = false;
                ap_active = true;
                ap_policy.started(milliseconds());
                disconnected_since = milliseconds();
                ip_address[0] = 0;
            }
            ESP_ERROR_CHECK(esp_wifi_set_mode(s.wifi_ssid.empty() ? WIFI_MODE_AP : WIFI_MODE_APSTA));
            wifi_config_t ap{};
            std::strcpy(reinterpret_cast<char *>(ap.ap.ssid), "Betlem-AP");
            std::memcpy(ap.ap.password, s.ap_password.data(), s.ap_password.size());
            ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
            ap.ap.max_connection = 4;
            ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
            if (!s.wifi_ssid.empty()) {
                wifi_config_t sta{};
                std::memcpy(sta.sta.ssid, s.wifi_ssid.data(), s.wifi_ssid.size());
                std::memcpy(sta.sta.password, s.wifi_password.data(), s.wifi_password.size());
                ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta));
            }
            ESP_ERROR_CHECK(esp_wifi_start());
            ESP_LOGI("wifi", "Service AP: Betlem-AP, web %s://192.168.4.1", web_scheme());
            if (!s.wifi_ssid.empty())
                esp_wifi_connect();
            retry = milliseconds() + 5000;
            previous_ssid = s.wifi_ssid;
            previous_password = s.wifi_password;
            previous_ap = s.ap_password;
            initialized = true;
        }
        bool is_connected, is_ap, service_mode;
        int64_t since_down;
        {
            SettingsGuard g;
            is_connected = connected;
            is_ap = ap_active;
            since_down = disconnected_since;
            service_mode = ap_policy.explicit_hold_active(milliseconds());
        }
        const int64_t now = milliseconds();
        if (service_mode && !is_ap) {
            ESP_ERROR_CHECK(esp_wifi_set_mode(s.wifi_ssid.empty() ? WIFI_MODE_AP : WIFI_MODE_APSTA));
            {
                SettingsGuard g;
                ap_active = true;
            }
            is_ap = true;
            ESP_LOGI("wifi", "Service AP enabled for 15 minutes at %s://192.168.4.1", web_scheme());
        }
        if (!s.wifi_ssid.empty()) {
            if (!is_connected && now >= retry) {
                esp_wifi_connect();
                retry = now + 5000;
            }
            if (!is_connected && !is_ap && since_down && now - since_down >= 25000) {
                ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
                {
                    SettingsGuard g;
                    ap_active = true;
                }
                ESP_LOGI("wifi", "Wi-Fi unavailable; fallback AP enabled");
            }
            if (is_connected && is_ap) {
                // Serialize shutdown with saves/BOOT, then recheck the policy.
                ApTransitionGuard transition;
                // Driver calls can wait for Wi-Fi task work; never hold settings_mutex.
                // If the client list is unavailable, keep AP available conservatively.
                wifi_sta_list_t clients{};
                const bool clients_known = esp_wifi_ap_get_sta_list(&clients) == ESP_OK;
                bool disable = false;
                {
                    SettingsGuard g;
                    disable = connected && ap_active && clients_known
                              && ap_policy.should_disable(milliseconds(), clients.num > 0);
                }
                if (disable) {
                    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
                    {
                        SettingsGuard g;
                        ap_active = false;
                    }
                    ESP_LOGI("wifi", "Wi-Fi stable; service AP grace elapsed with no AP clients");
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
} // namespace
void device_settings_init() {
    settings_mutex = xSemaphoreCreateMutex();
    ap_transition_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(settings_mutex && ap_transition_mutex ? ESP_OK : ESP_ERR_NO_MEM);
    load();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, nullptr));
    configure_prague_timezone();
    esp_sntp_config_t time_config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    time_config.sync_cb = time_synchronized;
    ESP_ERROR_CHECK(esp_netif_sntp_init(&time_config));
    if (xTaskCreate(wifi_manager, "wifi_settings", 6144, nullptr, 4, nullptr) != pdPASS)
        ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
}
DeviceSettings device_settings_snapshot() {
    SettingsGuard g;
    DeviceSettings s;
    s.revision = stored.revision;
    s.bank_epoch = stored.bank_epoch;
    s.bank_mode = BankMode(stored.mode);
    s.wifi_ssid = stored.ssid;
    s.wifi_password = stored.wifi_password;
    s.ap_password = stored.ap_password;
    s.mock_url = stored.mock_url;
    s.bank_token = stored.token;
    s.wifi_open = stored.wifi_open;
    s.production_armed = stored.production_armed;
    return s;
}
bool device_bank_epoch_current(uint32_t epoch) {
    SettingsGuard g;
    return stored.bank_epoch == epoch;
}
bool device_bank_apply_if_current(uint32_t epoch, const std::function<void()> &action) {
    SettingsGuard g;
    if (stored.bank_epoch != epoch)
        return false;
    action();
    return true;
}
bool device_bank_progress(uint32_t epoch, uint64_t &id, bool &baselined) {
    SettingsGuard g;
    if (epoch != stored.bank_epoch)
        return false;
    auto *p = progress(stored, false);
    id = p ? p->high_id : 0;
    baselined = p && p->baselined;
    return true;
}
esp_err_t device_bank_checkpoint(uint32_t epoch, uint64_t id, bool baseline) {
    SettingsGuard g;
    if (epoch != stored.bank_epoch)
        return ESP_ERR_INVALID_STATE;
    Stored next = stored;
    auto *p = progress(next, true);
    p->high_id = std::max(p->high_id, id);
    p->baselined = baseline;
    esp_err_t e = persist(next);
    if (e == ESP_OK)
        stored = next;
    return e;
}
bool device_authorized(httpd_req_t *r, bool mutation) {
    web_security_headers(r);
    bool ok;
    {
        SettingsGuard g;
        ok =
            session_ok(r) && (!mutation || (same_origin(r) && secure_equal(header(r, "X-CSRF-Token"), csrf)));
    }
    if (!ok) {
        httpd_resp_set_status(r, "401 Unauthorized");
        httpd_resp_set_type(r, "application/json");
        httpd_resp_sendstr(r, "{\"error\":\"login or CSRF required\"}");
    }
    return ok;
}
bool device_wifi_connected() {
    SettingsGuard g;
    return connected;
}
void device_settings_register_routes(httpd_handle_t server) {
    const httpd_uri_t routes[] = {{"/api/auth", HTTP_GET, auth_status, nullptr},
                                  {"/api/login", HTTP_POST, login, nullptr},
                                  {"/api/logout", HTTP_POST, logout, nullptr},
                                  {"/api/settings", HTTP_GET, get_settings, nullptr},
                                  {"/api/settings", HTTP_PUT, put_settings, nullptr}};
    for (const auto &route : routes)
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &route));
}

DeviceNetworkStatus device_network_status() {
    DeviceNetworkStatus status{};
    {
        SettingsGuard g;
        const int64_t now = milliseconds();
        status.connected = connected;
        status.ap_active = ap_active;
        status.wifi_configured = stored.ssid[0] != 0;
        status.service_mode = ap_policy.explicit_hold_active(now);
        status.ip = ip_address;
        status.ap_remaining_s = ap_policy.remaining_s(now, ap_active);
    }
    if (status.ap_active) {
        wifi_sta_list_t clients{};
        status.ap_client_connected = esp_wifi_ap_get_sta_list(&clients) == ESP_OK && clients.num > 0;
    }
    return status;
}
void device_request_service_ap() {
    {
        ApTransitionGuard transition;
        SettingsGuard g;
        ap_policy.extend(milliseconds());
    }
    ESP_LOGI("wifi", "Service AP requested by BOOT; credentials preserved");
}

int64_t device_last_time_sync_ms() {
    return last_time_sync_ms.load();
}
