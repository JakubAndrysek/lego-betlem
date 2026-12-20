#pragma once
#include <array>
#include <cstdint>
#include <string>
constexpr int64_t SESSION_LIFETIME_MS = 30 * 60 * 1000;
class SessionLifetime {
    int64_t deadline = -1;

public:
    void start(int64_t now) {
        deadline = now + SESSION_LIFETIME_MS;
    }
    void clear() {
        deadline = -1;
    }
    bool valid(int64_t now) const {
        return deadline >= 0 && now >= 0 && now < deadline;
    }
};
class LoginLimiter {
    struct Bucket {
        std::string peer;
        int64_t since = 0;
        int attempts = 0;
    };
    std::array<Bucket, 16> buckets{};

public:
    bool take(const std::string &peer, int64_t now);
    void success(const std::string &peer);
};
