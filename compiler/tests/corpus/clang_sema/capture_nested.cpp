// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx1z-constexpr-lambdas.cpp, test_captures_1::ns2 and ns3.
constexpr int sum(int n) {
    auto counter = [i = n](auto f) mutable { return f(i); };
    auto ref = counter([](int& item) { return [&item] { return ++item; }; });
    auto copy = counter([](int item) { return [item]() mutable { return ++item; }; });
    int first = ref();
    int second = ref();
    int local = copy();
    return first + second + local + counter([](int x) { return x; });
}
static_assert(sum(3) == 18);
int main() { return sum(9); }
