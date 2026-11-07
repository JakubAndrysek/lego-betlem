#pragma once
#include <cstdint>
#include <string>
// Host-testable validation. No secret values are included in error strings.
bool valid_wifi(const std::string &ssid, const std::string &password, bool open_network);
bool valid_admin_password(const std::string &password);
bool valid_bank_token(const std::string &token);
bool valid_mock_url(const std::string &url);
bool secure_equal(const std::string &a, const std::string &b);
std::string production_period_url(const std::string &token, int64_t utc_seconds);
