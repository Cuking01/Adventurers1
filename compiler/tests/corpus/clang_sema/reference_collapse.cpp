// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted for execution from Clang 18.1.8 SemaCXX/rval-references.cpp.
// Use live objects for all returned references.
using Right = int&&;
using Left = int&;
using First = Right&;
using Second = Left&&;
using Function = int();
int sample() { return 5; }
Function&& source() { return sample; }
int select(int&) { return 1; }
int select(int&&) { return 2; }
int prefer(const int&) { return 3; }
int prefer(int&&) { return 4; }

int main() {
    int n = 4;
    First a = n;
    Second b = n;
    Right c = static_cast<int&&>(n);
    a += 7;
    ++b;
    Function&& r = sample;
    Function& l = source();
    return n + select(c) + select(static_cast<Right>(n)) + prefer(n) + prefer(0) + r() + l();
}
