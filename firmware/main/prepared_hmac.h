#pragma once
#include <array>
#include <cstddef>
// Standard HMAC-SHA256 with reusable inner/outer SHA-256 prefix states.
// Hash supplies start/update/finish/clone and secure wipe, using a trusted SHA provider.
template <class Hash> class PreparedHmac256 {
    Hash inner, outer, work;
    bool ready = false;

public:
    bool init(const unsigned char *key, size_t size) {
        std::array<unsigned char, 64> pad{};
        bool ok = true;
        if (size > pad.size()) {
            ok = work.start() && work.update(key, size) && work.finish(pad.data());
        } else
            for (size_t i = 0; i < size; i++)
                pad[i] = key[i];
        for (auto &v : pad)
            v ^= 0x36;
        ok = ok && inner.start() && inner.update(pad.data(), pad.size());
        for (auto &v : pad)
            v ^= 0x36 ^ 0x5c;
        ok = ok && outer.start() && outer.update(pad.data(), pad.size());
        Hash::wipe(pad.data(), pad.size());
        ready = ok;
        return ok;
    }
    bool compute(const unsigned char *data, size_t size, unsigned char *output) {
        std::array<unsigned char, 32> digest{};
        bool ok = ready && work.clone(inner) && work.update(data, size) && work.finish(digest.data())
                  && work.clone(outer) && work.update(digest.data(), digest.size()) && work.finish(output);
        Hash::wipe(digest.data(), digest.size());
        return ok;
    }
};
