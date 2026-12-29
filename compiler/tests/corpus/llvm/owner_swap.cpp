// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/utilities/smartptr/unique.ptr/unique.ptr.special/swap.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <memory>
#include <utility>

int live = 0, releases = 0;
struct Entry {
    int id;
    explicit Entry(int n) : id(n) { ++live; }
    ~Entry() { --live; }
};
struct Reclaim {
    int id;
    void operator()(Entry* p) const {
        if (id == p->id) ++releases;
        delete p;
    }
};
int main() {
    {
        std::unique_ptr<Entry, Reclaim> a(new Entry(1), Reclaim{1}), b(new Entry(2), Reclaim{2});
        auto first = a.get();
        auto next = b.get();
        std::swap(a, b);
        if (a.get() != next || b.get() != first || live != 2) return __LINE__;
        if (a.get_deleter().id != 2 || b.get_deleter().id != 1) return __LINE__;
        if (a->id != 2 || b->id != 1) return __LINE__;
    }
    return live || releases != 2 ? __LINE__ : 0;
}
