#include "bank_protocol.h"
#include <cassert>
#include <string>
static std::string tx(const char *id, const char *amount, const char *currency = "CZK") {
    return std::string("{\"column22\":{\"value\":") + id + "},\"column1\":{\"value\":" + amount
           + "},\"column14\":{\"value\":\"" + currency
           + "\"},\"column10\":{\"value\":\"Jan Novák\"},\"column16\":{\"value\":\"Děkuji\"}}";
}
static std::string envelope(const std::string &txs) {
    return "{\"accountStatement\":{\"transactionList\":{\"transaction\":[" + txs + "]}}}";
}
int main() {
    uint64_t id = 0;
    assert(parse_transaction_id("18446744073709551615", id) && id == UINT64_MAX);
    assert(!parse_transaction_id("18446744073709551616", id));
    assert(!parse_transaction_id("-1", id));
    assert(!parse_transaction_id("1x", id));
    assert(!parse_transaction_id("0", id));
    std::vector<Donation> result;
    assert(parse_bank(envelope(tx("10000000002", "50.25") + "," + tx("10000000001", "10")), result));
    assert(result.size() == 2 && result[0].id == 10000000001ULL && result[1].id == 10000000002ULL);
    assert(result[1].amount == 50.25 && result[1].donor == "Jan Novák" && result[1].message == "Děkuji");
    result.clear();
    assert(parse_bank(envelope(tx("\"18446744073709551615\"", "100")), result));
    assert(result[0].id == UINT64_MAX);
    result.clear();
    assert(!parse_bank(envelope(tx("9007199254740992", "50")), result));
    result.clear();
    assert(parse_bank(envelope(tx("1", "-10") + "," + tx("2", "0") + "," + tx("3", "20", "EUR")), result));
    assert(result[0].amount < 0 && result[1].amount == 0 && result[2].amount == 0);
    result.clear();
    assert(parse_bank("{\"accountStatement\":{\"transactionList\":null}}", result) && result.empty());
    assert(!parse_bank("{}", result));
    assert(!parse_bank("not JSON", result));
    assert(!parse_bank(envelope(tx("\"bad-id\"", "10")), result));

    // Reproduce the reported HTTP 200 response size and movement count.
    std::string movements;
    for (int id = 1; id <= 40; ++id) {
        if (!movements.empty())
            movements += ',';
        movements += tx(std::to_string(id).c_str(), "50");
    }
    std::string report = envelope(movements);
    report.insert(report.size() - 1, ",\"extra\":\"\"");
    report.insert(report.size() - 2, 38036 - report.size(), 'x');
    assert(report.size() == 38036);
    result.clear();
    assert(parse_bank(report, result) && result.size() == 40);
    report.insert(report.size() - 2, BANK_RESPONSE_LIMIT - report.size(), 'x');
    result.clear();
    assert(parse_bank(report, result) && result.size() == 40);
    report.insert(report.size() - 2, 1, 'x');
    assert(!parse_bank(report, result));
}
