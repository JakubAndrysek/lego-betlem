#pragma once
#include <string>

#include <cstddef>
#include "cJSON.h"

// Parse an untrusted object with at most eight nested containers. length excludes
// the terminator and must not exceed max_length. Embedded NULs, duplicate keys,
// and trailing data are rejected. The caller owns the result (cJSON_Delete).
cJSON *safe_json_parse(const char *data, size_t length, size_t max_length);
// The caller supplies a buffer with a NUL at data[length].
cJSON *safe_json_parse_terminated(const char *data, size_t length, size_t max_length);
