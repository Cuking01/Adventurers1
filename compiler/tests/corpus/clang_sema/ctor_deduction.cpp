// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted from Clang 18.1.8 SemaCXX/cxx1z-class-template-argument-deduction.cpp,
// default_args_from_ctor and variadic (PR32673).
#include <type_traits>
template<class A> struct Duo {
    A head;
    int tail;
    template<class B> Duo(A x = 0, B y = 0) : head(x), tail(static_cast<int>(y)) {}
};
template<class T> struct Group {
    int count;
    template<class... U> Group(T, U... tail) : count(sizeof...(tail)) {}
};
int main() {
    Duo pair(12, 23.0);
    Group mixed(0, 1, 2.0, 'm');
    Group lone(5.0);
    static_assert(std::is_same_v<decltype(pair), Duo<int>>);
    static_assert(std::is_same_v<decltype(mixed), Group<int>>);
    static_assert(std::is_same_v<decltype(lone), Group<double>>);
    return pair.head + pair.tail + mixed.count + lone.count;
}
