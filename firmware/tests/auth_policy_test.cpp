#include "auth_policy.h"
#include <cassert>
int main() {
    SessionLifetime s;
    assert(!s.valid(0));
    s.start(1000);
    assert(s.valid(1001));
    assert(s.valid(1000 + SESSION_LIFETIME_MS - 1));
    for (int64_t t = 1000; t < 1000 + SESSION_LIFETIME_MS; t += 1000)
        assert(s.valid(t));
    assert(!s.valid(1000 + SESSION_LIFETIME_MS)); // Frequent polling cannot extend it.
    s.clear();
    assert(!s.valid(1001));
    LoginLimiter rate;
    for (int i = 0; i < 5; i++)
        assert(rate.take("192.0.2.1", 0));
    assert(!rate.take("192.0.2.1", 100));
    assert(rate.take("192.0.2.2", 100)); // One client cannot consume another's quota.
    rate.success("192.0.2.2");
    assert(!rate.take("192.0.2.1", 200));
    assert(rate.take("192.0.2.1", 60000));
    for (int i = 0; i < 100; i++)
        rate.take("public-peer-" + std::to_string(i), 1000);
    assert(rate.take("192.0.2.3", 61000)); // Bounded table can reclaim old clients.
}
