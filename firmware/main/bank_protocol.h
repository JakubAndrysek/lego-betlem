#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
inline constexpr std::size_t BANK_RESPONSE_LIMIT = 128 * 1024;
struct Donation {
    uint64_t id;
    double amount;
    std::string donor, message;
};
bool parse_bank(const char *body, std::size_t length, std::vector<Donation> &result);
bool parse_bank(const std::string &body, std::vector<Donation> &result);
bool parse_transaction_id(const char *text, uint64_t &id);
