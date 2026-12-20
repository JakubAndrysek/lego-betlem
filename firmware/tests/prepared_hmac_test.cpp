#include "prepared_hmac.h"
#include "password_kdf.h"
#include <CommonCrypto/CommonDigest.h>
#include <CommonCrypto/CommonKeyDerivation.h>
#include <CommonCrypto/CommonCryptoError.h>
#include <cassert>
#include <string>
class Hash {
    CC_SHA256_CTX context{};

public:
    bool start() {
        return CC_SHA256_Init(&context) == 1;
    }
    bool update(const unsigned char *p, size_t n) {
        return CC_SHA256_Update(&context, p, CC_LONG(n)) == 1;
    }
    bool finish(unsigned char *p) {
        return CC_SHA256_Final(p, &context) == 1;
    }
    bool clone(const Hash &other) {
        context = other.context;
        return true;
    }
    static void wipe(unsigned char *p, size_t n) {
        volatile unsigned char *v = p;
        while (n--)
            *v++ = 0;
    }
};
static std::string hex(const unsigned char *p) {
    std::string s;
    const char *d = "0123456789abcdef";
    for (int i = 0; i < 32; i++) {
        s += d[p[i] >> 4];
        s += d[p[i] & 15];
    }
    return s;
}
static void check(const std::string &key, const std::string &message, const char *expected) {
    PreparedHmac256<Hash> hmac;
    assert(hmac.init(reinterpret_cast<const unsigned char *>(key.data()), key.size()));
    unsigned char out[32];
    for (int i = 0; i < 3; i++) {
        assert(hmac.compute(reinterpret_cast<const unsigned char *>(message.data()), message.size(), out));
        assert(hex(out) == expected);
    }
}
int main() {
    // RFC 4231: short keys, long keys and context reuse.
    check(std::string(20, '\x0b'), "Hi There",
          "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
    check("Jefe", "what do ya want for nothing?",
          "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
    check(std::string(131, '\xaa'), "Test Using Larger Than Block-Size Key - Hash Key First",
          "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");
    PreparedHmac256<Hash> hmac;
    const std::string password = "password", salt = "salt";
    assert(hmac.init(reinterpret_cast<const unsigned char *>(password.data()), password.size()));
    unsigned char out[32];
    assert(pbkdf2_sha256_32(
        reinterpret_cast<const unsigned char *>(salt.data()), salt.size(), 4096,
        [&](const unsigned char *p, size_t n, unsigned char *o) { return hmac.compute(p, n, o); }, []() {},
        out));
    assert(hex(out) == "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
    // The faster path must accept stored hashes at both old and new work factors.
    for (uint32_t iterations : {1000, 6000, 60000}) {
        const std::string long_password(96, 'K'), binary_salt(16, 'S');
        PreparedHmac256<Hash> prepared;
        assert(prepared.init(reinterpret_cast<const unsigned char *>(long_password.data()),
                             long_password.size()));
        assert(pbkdf2_sha256_32(
            reinterpret_cast<const unsigned char *>(binary_salt.data()), binary_salt.size(), iterations,
            [&](const unsigned char *p, size_t n, unsigned char *o) { return prepared.compute(p, n, o); },
            []() {}, out));
        unsigned char reference[32];
        assert(CCKeyDerivationPBKDF(kCCPBKDF2, long_password.data(), long_password.size(),
                                    reinterpret_cast<const unsigned char *>(binary_salt.data()),
                                    binary_salt.size(), kCCPRFHmacAlgSHA256, iterations, reference,
                                    sizeof(reference))
               == kCCSuccess);
        assert(hex(out) == hex(reference));
    }
}
