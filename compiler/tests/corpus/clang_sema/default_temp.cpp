// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/default-argument-temporaries.cpp.
int live, calls;
struct Guard {
    Guard(void* p = nullptr) { if (!p) ++live; }
    Guard(const Guard&) = delete;
    ~Guard() { --live; ++calls; }
};
struct Accept {
    int during;
    Accept(Guard value = Guard()) : during(live) {}
};
int main() {
    (void)Guard();
    Accept one;
    int observed = Accept().during;
    return one.during + observed + calls * 10 + live;
}
