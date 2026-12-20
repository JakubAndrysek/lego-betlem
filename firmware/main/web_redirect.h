#pragma once
#include <string>

// local_host is a numeric address obtained from getsockname/inet_ntop, never Host.
// IPv6 addresses must already be enclosed in brackets.
std::string https_redirect_url(const std::string &local_host, const std::string &uri);
// Dual-stack listeners report IPv4 clients as IPv4-mapped IPv6 addresses.
std::string https_ipv6_redirect_host(const unsigned char address[16], const std::string &formatted);
