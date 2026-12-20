#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
using HmacSha256 = std::function<bool(const unsigned char *, size_t, unsigned char *)>;
// Standard PBKDF2-HMAC-SHA256, exactly one 32-byte output block.
// Callback owns the password key; yielding keeps the RTOS watchdog serviced.
bool pbkdf2_sha256_32(const unsigned char *salt, size_t salt_length, uint32_t iterations,
                      const HmacSha256 &hmac, const std::function<void()> &yield, unsigned char *output);
