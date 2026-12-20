#include "password_kdf.h"
#include <CommonCrypto/CommonHMAC.h>
#include <cassert>
#include <string>
static std::string digest(uint32_t iterations, int &yields) {
    const std::string password = "password", salt = "salt";
    unsigned char output[32];
    bool ok = pbkdf2_sha256_32(
        reinterpret_cast<const unsigned char *>(salt.data()), salt.size(), iterations,
        [&](const unsigned char *data, size_t n, unsigned char *out) {
            CCHmac(kCCHmacAlgSHA256, password.data(), password.size(), data, n, out);
            return true;
        },
        [&]() { yields++; }, output);
    assert(ok);
    std::string hex;
    const char *alphabet = "0123456789abcdef";
    for (auto byte : output) {
        hex += alphabet[byte >> 4];
        hex += alphabet[byte & 15];
    }
    return hex;
}
int main() {
    int yields = 0;
    assert(digest(1, yields) == "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
    assert(digest(2, yields) == "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");
    assert(digest(4096, yields) == "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
    assert(yields > 0);
    unsigned char out[32], salt[16] = {};
    assert(!pbkdf2_sha256_32(
        salt, sizeof(salt), 0, [](const unsigned char *, size_t, unsigned char *) { return true; }, []() {},
        out));
    assert(!pbkdf2_sha256_32(
        salt, sizeof(salt), 10, [](const unsigned char *, size_t, unsigned char *) { return false; }, []() {},
        out));
}
