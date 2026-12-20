#include "web_redirect.h"
#include <cassert>

int main() {
    const unsigned char mapped[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 255, 255, 192, 168, 2, 109};
    assert(https_ipv6_redirect_host(mapped, "::FFFF:192.168.2.109") == "192.168.2.109");
    const unsigned char native[16] = {0xfd, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
    assert(https_ipv6_redirect_host(native, "fd00::1") == "[fd00::1]");
    assert(https_redirect_url("192.168.2.109", "/") == "https://192.168.2.109/");
    assert(https_redirect_url("192.168.4.1", "/settings?tab=power")
           == "https://192.168.4.1/settings?tab=power");
    assert(https_redirect_url("[fd00::1]", "/x") == "https://[fd00::1]/x");
    assert(https_redirect_url("192.168.2.109", "//evil.example/") == "https://192.168.2.109//evil.example/");
    assert(https_redirect_url("192.168.2.109", "https://evil.example/").empty());
    assert(https_redirect_url("192.168.2.109", "/\r\nX-Test: injected").empty());
    assert(https_redirect_url("192.168.2.109", std::string("/x\0y", 5)).empty());
}
