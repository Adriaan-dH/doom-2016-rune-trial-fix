#include "../src/circle_policy.hpp"
#include <cstdio>

using namespace doom::circle;

int main() {
    Catalog complete;
    for (int i = 0; i < 12; ++i)
        complete.add(i, rune_names[size_t(i)], true);
    const auto all = complete.finish();
    if (!eligible(true, true, true, all))
        return 1;
    // Every single missing rune must block the native award request.
    for (int missing = 0; missing < 12; ++missing) {
        Catalog partial;
        for (int i = 0; i < 12; ++i)
            partial.add(i, rune_names[size_t(i)], i != missing);
        if (eligible(true, true, true, partial.finish()))
            return 2;
    }
    Catalog duplicate;
    for (int i = 0; i < 12; ++i)
        duplicate.add(0, rune_names[0], true);
    if (duplicate.finish().valid)
        return 3;
    Catalog wrong_name;
    for (int i = 0; i < 12; ++i)
        wrong_name.add(i, rune_names[0], true);
    if (wrong_name.finish().valid)
        return 4;
    Catalog short_catalog;
    for (int i = 0; i < 11; ++i)
        short_catalog.add(i, rune_names[size_t(i)], true);
    if (short_catalog.finish().valid)
        return 5;
    if (eligible(false, true, true, all) || eligible(true, false, true, all) ||
        eligible(true, true, false, all) || eligible(true, true, true, {false, all_runes}))
        return 6;
    RetryWindow retries;
    retries.begin(100);
    if (retries.due(1099) || !retries.due(1100))
        return 7;
    for (unsigned i = 0; i < 3; ++i) {
        const uint64_t time = 1100 + i * 10000;
        if (!retries.may_request(time))
            return 8;
        retries.submitted(time, i == 1);
        if (retries.may_request(time + 1))
            return 9;
    }
    if (retries.may_request(40000) || !retries.expired(31100) || !retries.accepted)
        return 10;
    retries.begin(0);
    if (!retries.expired(90000) || retries.expired(89999))
        return 11;
    if (!stored_completion(app_id, backend_name, 0, 0) || stored_completion(app_id, "ach_17", 0, 0) ||
        stored_completion(1, backend_name, 0, 0) || stored_completion(app_id, backend_name, 12, 12) ||
        stored_completion(app_id, backend_name, 0, 12))
        return 12;
    std::puts(
        "PASS: all twelve canonical runes required, context guards, bounded retries and exact stored callback.");
}
