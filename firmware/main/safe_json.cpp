#include "safe_json.h"

#include <cstdlib>
#include <cstring>
#include <limits>

namespace {
constexpr size_t max_depth = 8;

// Reject excessive nesting before entering cJSON's recursive parser. Track
// strings and escapes so braces inside a string do not consume stack depth.
bool valid_envelope(const char *data, size_t length) {
    char containers[max_depth];
    size_t depth = 0;
    bool in_string = false;
    for (size_t i = 0; i < length; ++i) {
        const unsigned char ch = static_cast<unsigned char>(data[i]);
        if (ch == 0)
            return false;
        if (in_string) {
            if (ch < 0x20)
                return false;
            if (ch == '\\') {
                if (++i >= length || data[i] == '\0')
                    return false;
                // cJSON strings are NUL-terminated and cannot represent a
                // decoded U+0000 without truncating values or object keys.
                if (data[i] == 'u' && length - i >= 5 && std::memcmp(data + i + 1, "0000", 4) == 0)
                    return false;
            } else if (ch == '"') {
                in_string = false;
            }
        } else if (ch == '"') {
            in_string = true;
        } else if (ch == '{' || ch == '[') {
            if (depth == max_depth)
                return false;
            containers[depth++] = static_cast<char>(ch);
        } else if (ch == '}' || ch == ']') {
            if (depth == 0 || containers[depth - 1] != (ch == '}' ? '{' : '['))
                return false;
            --depth;
        } else if (ch < 0x20 && ch != '\t' && ch != '\r' && ch != '\n') {
            return false;
        }
    }
    return !in_string && depth == 0;
}

// This traversal is bounded by the envelope check, including on rejected input.
bool unique_keys(const cJSON *container) {
    for (const cJSON *item = container->child; item != nullptr; item = item->next) {
        if (cJSON_IsObject(container)) {
            for (const cJSON *other = item->next; other != nullptr; other = other->next) {
                if (std::strcmp(item->string, other->string) == 0)
                    return false;
            }
        }
        if ((cJSON_IsObject(item) || cJSON_IsArray(item)) && !unique_keys(item))
            return false;
    }
    return true;
}
} // namespace

static cJSON *parse_terminated(const char *terminated, size_t length) {
    const char *end = nullptr;
    cJSON *root = cJSON_ParseWithLengthOpts(terminated, length + 1, &end, true);
    const bool complete = end == terminated + length;
    if (root != nullptr && (!complete || !cJSON_IsObject(root) || !unique_keys(root))) {
        cJSON_Delete(root);
        return nullptr;
    }
    return root;
}

cJSON *safe_json_parse(const char *data, size_t length, size_t max_length) {
    if (data == nullptr || length == 0 || length > max_length || length == std::numeric_limits<size_t>::max()
        || !valid_envelope(data, length))
        return nullptr;

    char *terminated = static_cast<char *>(std::malloc(length + 1));
    if (terminated == nullptr)
        return nullptr;
    std::memcpy(terminated, data, length);
    terminated[length] = '\0';
    auto *root = parse_terminated(terminated, length);
    std::free(terminated);
    return root;
}

cJSON *safe_json_parse_terminated(const char *data, size_t length, size_t max_length) {
    if (!data || !length || length > max_length || length == std::numeric_limits<size_t>::max()
        || data[length] != '\0' || !valid_envelope(data, length))
        return nullptr;
    return parse_terminated(data, length);
}
