#pragma once
#include <cstdint>
#include <string>
#include <vector>
struct Donation {
    uint64_t id;
    double amount;
    std::string donor, message;
};
bool parse_bank(const std::string &body, std::vector<Donation> &result);
bool parse_transaction_id(const char *text, uint64_t &id);
