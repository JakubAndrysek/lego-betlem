#include "web_transport.h"
#include "sdkconfig.h"
#include "web_csp.h"
#ifdef CONFIG_BETLEM_WEB_HTTPS
#include "esp_https_server.h"
#include "tls_credentials.h"
#include "web_redirect.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
static_assert(CONFIG_LWIP_MAX_SOCKETS >= 16,
              "HTTPS and HTTP redirect require CONFIG_LWIP_MAX_SOCKETS=16 or more");

namespace {
esp_err_t redirect_https(httpd_req_t *r) {
    sockaddr_storage address{};
    socklen_t length = sizeof(address);
    if (getsockname(httpd_req_to_sockfd(r), reinterpret_cast<sockaddr *>(&address), &length) != 0)
        return httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "local address unavailable");
    char text[INET6_ADDRSTRLEN]{};
    std::string host;
    if (address.ss_family == AF_INET) {
        if (!inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(&address)->sin_addr, text, sizeof(text)))
            return ESP_FAIL;
        host = text;
    } else if (address.ss_family == AF_INET6) {
        if (!inet_ntop(AF_INET6, &reinterpret_cast<sockaddr_in6 *>(&address)->sin6_addr, text, sizeof(text)))
            return ESP_FAIL;
        host = https_ipv6_redirect_host(reinterpret_cast<sockaddr_in6 *>(&address)->sin6_addr.s6_addr, text);
    } else
        return ESP_FAIL;
    const std::string target = https_redirect_url(host, r->uri);
    if (target.empty())
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "invalid request path");
    // No fragment in Location: browsers inherit the original #section.
    web_security_headers(r);
    httpd_resp_set_status(r, "302 Found");
    httpd_resp_set_hdr(r, "Location", target.c_str());
    return httpd_resp_send(r, nullptr, 0);
}
esp_err_t start_redirect(const httpd_config_t &config) {
    httpd_config_t redirect = config;
    redirect.server_port = 80;
    redirect.ctrl_port = config.ctrl_port + 1; // Separate HTTPD instances need distinct control ports.
    redirect.stack_size = 4096;
    redirect.max_open_sockets = 2;
    redirect.max_uri_handlers = 2;
    redirect.recv_wait_timeout = 3;
    redirect.send_wait_timeout = 3;
    redirect.uri_match_fn = httpd_uri_match_wildcard;
    httpd_handle_t server = nullptr;
    esp_err_t result = httpd_start(&server, &redirect);
    if (result != ESP_OK)
        return result;
    const httpd_uri_t routes[] = {{"/*", HTTP_GET, redirect_https, nullptr},
                                  {"/*", HTTP_HEAD, redirect_https, nullptr}};
    for (const auto &route : routes) {
        result = httpd_register_uri_handler(server, &route);
        if (result != ESP_OK) {
            httpd_stop(server);
            return result;
        }
    }
    return ESP_OK;
}
}
#endif

bool web_uses_tls() {
#ifdef CONFIG_BETLEM_WEB_HTTPS
    return true;
#else
    return false;
#endif
}
const char *web_scheme() {
    return web_uses_tls() ? "https" : "http";
}
esp_err_t web_start_server(httpd_handle_t *server, const httpd_config_t &config) {
#ifdef CONFIG_BETLEM_WEB_HTTPS
    httpd_ssl_config_t tls = HTTPD_SSL_CONFIG_DEFAULT();
    tls.httpd = config;
    tls.httpd.server_port = 443;
    tls.httpd.stack_size = 12288;
    // TLS sockets consume more heap; leave space for the outbound Fio TLS client.
    tls.httpd.max_open_sockets = 3;
    tls.servercert = reinterpret_cast<const unsigned char *>(WEB_TLS_CERT);
    tls.servercert_len = sizeof(WEB_TLS_CERT);
    tls.prvtkey_pem = reinterpret_cast<const unsigned char *>(WEB_TLS_KEY);
    tls.prvtkey_len = sizeof(WEB_TLS_KEY);
    esp_err_t result = httpd_ssl_start(server, &tls);
    if (result != ESP_OK)
        return result;
    result = start_redirect(config);
    if (result != ESP_OK) {
        httpd_ssl_stop(*server);
        *server = nullptr;
    }
    return result;
#else
    return httpd_start(server, &config);
#endif
}
void web_security_headers(httpd_req_t *r) {
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    httpd_resp_set_hdr(r, "X-Content-Type-Options", "nosniff");
    httpd_resp_set_hdr(r, "Referrer-Policy", "no-referrer");
    httpd_resp_set_hdr(r, "X-Frame-Options", "DENY");
    httpd_resp_set_hdr(r, "Content-Security-Policy", WEB_CSP);
}
