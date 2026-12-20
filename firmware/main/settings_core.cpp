#include "settings_core.h"
#include <ctime>
#include <cstring>
bool valid_wifi(const std::string &ssid, const std::string &password, bool open) {
    if (ssid.size() > 32 || ssid.find('\0') != std::string::npos || password.find('\0') != std::string::npos)
        return false;
    if (ssid.empty())
        return password.empty();
    if (open)
        return password.empty();
    return password.size() >= 8 && password.size() <= 63;
}
bool valid_admin_password(const std::string &s) {
    return s.size() >= 12 && s.size() <= 96 && s.find('\0') == std::string::npos;
}
bool valid_bank_token(const std::string &s) {
    if (s.size() != 64)
        return false;
    for (unsigned char c : s)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
            return false;
    return true;
}
bool valid_mock_url(const std::string &s) {
    if (s.empty())
        return true;
    if (s.size() > 255 || s.rfind("http://", 0) != 0 || s.find('@') != std::string::npos)
        return false;
    for (unsigned char c : s)
        if (c <= 32 || c >= 127 || c == '#' || c == '\\')
            return false;
    const auto end = s.find('/', 7);
    return end != std::string::npos && end > 7;
}
bool secure_equal(const std::string &a, const std::string &b) {
    if (a.size() != b.size())
        return false;
    unsigned char difference = 0;
    for (size_t i = 0; i < a.size(); i++)
        difference |= a[i] ^ b[i];
    return difference == 0;
}
std::string production_period_url(const std::string &token, int64_t utc) {
    if (!valid_bank_token(token) || utc < 1735689600)
        return {};
    time_t end = time_t(utc), start = end - 7 * 24 * 60 * 60;
    struct tm first{}, last{};
    gmtime_r(&start, &first);
    gmtime_r(&end, &last);
    char a[11], b[11];
    if (!strftime(a, sizeof(a), "%Y-%m-%d", &first) || !strftime(b, sizeof(b), "%Y-%m-%d", &last))
        return {};
    return std::string("https://fioapi.fio.cz/v1/rest/periods/") + token + "/" + a + "/" + b
           + "/transactions.json";
}
