// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/ranges/range.adaptors/range.drop.while/begin.pass.cpp.
// See README.md for changes and LICENSE.TXT for the license and notices.
#include <ranges>

struct Probe {
    int* transfers;
    int* calls;
    int limit;
    Probe(int* t, int* c, int n) : transfers(t), calls(c), limit(n) {}
    Probe(const Probe& p) : transfers(p.transfers), calls(p.calls), limit(p.limit) { ++*transfers; }
    Probe(Probe&& p) : transfers(p.transfers), calls(p.calls), limit(p.limit) { ++*transfers; }
    bool operator()(int n) const { ++*calls; return n < limit; }
};
template<class V> concept HasBegin = requires(V& view) { view.begin(); };

bool check(int* start, int count, int threshold, int skipped) {
    int transfers = 0;
    int calls = 0;
    auto input = std::ranges::subrange(start, start + count);
    auto view = std::views::drop_while(input, Probe(&transfers, &calls, threshold));
    static_assert(HasBegin<decltype(view)>);
    static_assert(!HasBegin<const decltype(view)>);
    int before = transfers;
    int expected = skipped < count ? skipped + 1 : skipped;
    for (int i = 0; i < 10; ++i) {
        if (view.begin() != start + skipped || calls != expected || transfers != before) return false;
    }
    return true;
}
int main() {
    int data[] = {1, 2, 3, 2, 1};
    if (!check(data, 0, 3, 0)) return __LINE__;
    if (!check(data, 1, 1, 0) || !check(data, 1, 2, 1)) return __LINE__;
    if (!check(data, 5, 1, 0) || !check(data, 5, 4, 5)) return __LINE__;
    if (!check(data, 5, 3, 2)) return __LINE__;
    return 0;
}
