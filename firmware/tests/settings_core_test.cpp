#include "settings_core.h"
#include <cassert>
int main() {
    assert(valid_wifi("Wokwi-GUEST", "", true));
    assert(!valid_wifi("SSID", "short", false));
    assert(valid_wifi(std::string(32, 's'), std::string(63, 'p'), false));
    assert(!valid_wifi(std::string(33, 's'), std::string(8, 'p'), false));
    assert(!valid_wifi("SSID", "password", true));
    assert(valid_wifi("", "", false));
    assert(!valid_wifi("", "password", false));
    assert(!valid_wifi(std::string("x\0y", 3), "password", false));
    assert(valid_admin_password("wokwi-test-only"));
    assert(!valid_admin_password("short"));
    assert(valid_bank_token(std::string(64, 'A')));
    assert(!valid_bank_token(std::string(63, 'A')));
    assert(!valid_bank_token(std::string(63, 'A') + "/"));
    assert(valid_mock_url("http://host.wokwi.internal:8081/v1/rest/last/mock-token/transactions.json"));
    assert(!valid_mock_url("https://host/path"));
    assert(!valid_mock_url("http://user:password@host/path"));
    assert(!valid_mock_url("http://host/path\n"));
    assert(valid_mock_url(""));
    assert(secure_equal("abc", "abc"));
    assert(!secure_equal("abc", "abd"));
    assert(!secure_equal("abc", "abcd"));
    const std::string token(64, 'A');
    assert(production_period_url(token, 1767225600)
           == "https://fioapi.fio.cz/v1/rest/periods/" + token + "/2025-12-25/2026-01-01/transactions.json");
    assert(production_period_url(token, 0).empty());
    assert(production_period_url("bad", 1767225600).empty());
}
