// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted for execution from Clang 18.1.8 SemaCXX/overload-call.cpp,
// DerivedToBaseVsVoid and DerivedToBase.
struct Base {};
struct Derived : Base {};
struct Leaf : Derived {};
int pointer(void*) { return -1; }
int pointer(const Base*) { return 17; }
int object(const Base&) { return -2; }
int object(Derived) { return 25; }
int main() {
    Derived d;
    return pointer(&d) + object(Leaf{});
}
