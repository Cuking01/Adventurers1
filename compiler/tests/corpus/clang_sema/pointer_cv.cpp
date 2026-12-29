// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/overload-call.cpp, PR7224.
struct Parent {};
struct Child : Parent {};
int choose(Parent* const) { return 40; }
int choose(const Parent* const) { return 2; }
int main() {
    Child object;
    Child* const left = &object;
    const Child* const right = &object;
    return choose(left) + choose(right);
}
