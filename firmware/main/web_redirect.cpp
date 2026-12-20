#include "web_redirect.h"
#include <algorithm>

std::string https_ipv6_redirect_host(const unsigned char address[16], const std::string &formatted) {
    if (std::all_of(address, address + 10, [](unsigned char b) { return b == 0; }) && address[10] == 255
        && address[11] == 255)
        return std::to_string(address[12]) + "." + std::to_string(address[13]) + "."
               + std::to_string(address[14]) + "." + std::to_string(address[15]);
    return "[" + formatted + "]";
}

std::string https_redirect_url(const std::string &local_host, const std::string &uri) {
    if (uri.empty() || uri.front() != '/')
        return {};
    for (unsigned char c : uri)
        if (c < 0x20 || c == 0x7f)
            return {};
    return "https://" + local_host + uri;
}
