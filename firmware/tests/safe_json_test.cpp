#include "safe_json.h"

#include <cassert>
#include <string>

static bool accepts(const std::string &input, size_t limit = 2048) {
    cJSON *root = safe_json_parse(input.data(), input.size(), limit);
    const bool accepted = root != nullptr;
    cJSON_Delete(root);
    return accepted;
}

int main() {
    assert(accepts("{}"));
    assert(accepts(R"({"lights":[{"schedule":{"start":"16:00"},"pins":[1,2]}]})"));
    assert(accepts(R"({"text":"{[\\\"}]}","other":"\\u0000"})"));
    assert(accepts(" \t{\"a\":1}\r\n"));
    assert(accepts("{}", 2));
    assert(!accepts("{}", 1));
    assert(!accepts(""));
    assert(!safe_json_parse(nullptr, 1, 2048));
    assert(!accepts("[]"));
    assert(!accepts("null"));
    assert(!accepts("{}{}"));
    assert(!accepts("{} garbage"));
    assert(!accepts(std::string("{}\0", 3)));
    assert(!accepts(std::string("{\"a\":\"x\0y\"}", 11)));
    assert(!accepts(R"({"a":"\u0000hidden"})"));
    assert(!accepts(R"({"a\u0000hidden":1})"));
    assert(!accepts(R"({"a":1,"a":2})"));
    assert(!accepts(R"({"a":1,"\u0061":2})"));
    assert(!accepts(R"({"nested":{"x":1,"x":2}})"));
    assert(accepts(R"({"a":{"x":1},"b":{"x":2}})"));
    const std::string depth_eight = "{\"v\":" + std::string(7, '[') + "0" + std::string(7, ']') + "}";
    assert(accepts(depth_eight));
    const std::string depth_nine = "{\"v\":" + std::string(8, '[') + "0" + std::string(8, ']') + "}";
    assert(!accepts(depth_nine));
    const std::string deep_arrays = "{\"v\":" + std::string(790, '[') + "0" + std::string(790, ']') + "}";
    assert(deep_arrays.size() < 1600);
    assert(!accepts(deep_arrays));
    std::string deep_objects;
    for (int i = 0; i < 260; ++i)
        deep_objects += "{\"v\":";
    deep_objects += "0" + std::string(260, '}');
    assert(deep_objects.size() < 1600);
    assert(!accepts(deep_objects));
    // The component's recursion limit also protects direct cJSON consumers.
    cJSON *direct = cJSON_Parse(depth_nine.c_str());
    assert(direct == nullptr);
    cJSON_Delete(direct);
}
