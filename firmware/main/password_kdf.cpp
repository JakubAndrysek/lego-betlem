#include "password_kdf.h"
#include <array>
#include <cstring>
bool pbkdf2_sha256_32(const unsigned char *salt, size_t salt_length, uint32_t iterations,
                      const HmacSha256 &hmac, const std::function<void()> &yield, unsigned char *output) {
    if (!salt || salt_length > 64 || !iterations || !output)
        return false;
    std::array<unsigned char, 68> initial{};
    std::memcpy(initial.data(), salt, salt_length);
    initial[salt_length + 3] = 1;
    std::array<unsigned char, 32> current{}, next{};
    if (!hmac(initial.data(), salt_length + 4, current.data()))
        return false;
    std::memcpy(output, current.data(), 32);
    for (uint32_t i = 1; i < iterations; i++) {
        if (!hmac(current.data(), current.size(), next.data()))
            return false;
        for (size_t j = 0; j < current.size(); j++)
            output[j] ^= next[j];
        current = next;
        if (i % 128 == 0)
            yield();
    }
    return true;
}
