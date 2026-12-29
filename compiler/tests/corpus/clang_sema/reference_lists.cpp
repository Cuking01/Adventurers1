// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx0x-initializer-references.cpp, reference::overloading.
struct One {
    int x;
    constexpr One(int n) : x(n) {}
};
struct Pair { int first, second; };
constexpr int pick(const int& x) { return x; }
constexpr int pick(const One&) { return 1; }
constexpr int modify(int& x) { return ++x; }
constexpr int modify(const One& item) { return item.x; }
constexpr int add(const int& x) { return x; }
constexpr int add(const Pair& p) { return p.first + p.second; }
int main() {
    int n = 1;
    int a = modify({n});
    return pick({8}) + modify({10}) + add({5, 17}) + a;
}
