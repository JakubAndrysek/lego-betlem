#include "bank_protocol.h"
#include "safe_json.h"
#include <limits>
#include "cJSON.h"
#include <algorithm>
#include <cmath>
#include <cstring>
static cJSON *field(cJSON *transaction, const char *column) {
    return cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(transaction, column), "value");
}
bool parse_bank(const std::string &body, std::vector<Donation> &result) {
    return parse_bank(body.c_str(), body.size(), result);
}

bool parse_bank(const char *body, std::size_t length, std::vector<Donation> &result) {
    cJSON *root = safe_json_parse_terminated(body, length, BANK_RESPONSE_LIMIT);
    if (!root)
        return false;
    cJSON *statement = cJSON_GetObjectItemCaseSensitive(root, "accountStatement");
    cJSON *list = cJSON_GetObjectItemCaseSensitive(statement, "transactionList");
    cJSON *all = cJSON_GetObjectItemCaseSensitive(list, "transaction");
    if (cJSON_IsNull(list) || cJSON_IsNull(all)) {
        cJSON_Delete(root);
        return true;
    }
    if (!cJSON_IsArray(all) || cJSON_GetArraySize(all) > 128) {
        cJSON_Delete(root);
        return false;
    }
    cJSON *t = nullptr;
    cJSON_ArrayForEach(t, all) {
        Donation d{};
        cJSON *id = field(t, "column22");
        bool valid = false;
        if (cJSON_IsString(id))
            valid = parse_transaction_id(id->valuestring, d.id);
        else if (cJSON_IsNumber(id) && std::isfinite(id->valuedouble) && id->valuedouble > 0
                 && id->valuedouble <= 9007199254740991.0 && std::floor(id->valuedouble) == id->valuedouble) {
            d.id = uint64_t(id->valuedouble);
            valid = true;
        }
        cJSON *amount = field(t, "column1"), *currency = field(t, "column14"), *who = field(t, "column10"),
              *msg = field(t, "column16");
        if (!valid || !cJSON_IsNumber(amount) || !std::isfinite(amount->valuedouble)
            || !cJSON_IsString(currency)) {
            cJSON_Delete(root);
            return false;
        }
        d.amount = std::strcmp(currency->valuestring, "CZK") == 0 ? amount->valuedouble : 0;
        if (cJSON_IsString(who))
            d.donor = who->valuestring;
        if (cJSON_IsString(msg))
            d.message = msg->valuestring;
        result.push_back(d);
    }
    cJSON_Delete(root);
    std::sort(result.begin(), result.end(), [](const Donation &a, const Donation &b) { return a.id < b.id; });
    return true;
}

bool parse_transaction_id(const char *s, uint64_t &id) {
    if (!s || !*s)
        return false;
    uint64_t n = 0;
    for (; *s; s++) {
        if (*s < '0' || *s > '9')
            return false;
        unsigned digit = *s - '0';
        if (n > (std::numeric_limits<uint64_t>::max() - digit) / 10)
            return false;
        n = n * 10 + digit;
    }
    if (n == 0)
        return false;
    id = n;
    return true;
}
