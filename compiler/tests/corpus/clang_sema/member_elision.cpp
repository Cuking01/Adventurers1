// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx1z-copy-omission.cpp, AsMember.
int live, releases;
struct Entry {
    int key;
    explicit Entry(int v) : key(v) { ++live; }
    Entry(const Entry&) = delete;
    Entry(Entry&&) = delete;
    ~Entry() { --live; ++releases; }
};
Entry make(int n) { return Entry(n); }
struct Page {
    Entry record;
    explicit Page(int v) : record(make(v)) {}
};
int consume(Entry item) { return item.key + live; }
int main() {
    int result = 0;
    {
        Page p(20);
        if (live != 1 || releases) return 1;
        result = p.record.key + consume(make(18));
        if (live != 1 || releases != 1) return 2;
    }
    return result + releases;
}
