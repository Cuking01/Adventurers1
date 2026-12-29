// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Adapted to advcc from llvmorg-18.1.8 libcxx/test/std/utilities/function.objects/func.wrap/func.wrap.func/func.wrap.func.con/F.pass.cpp.
// See README.md for changes, LICENSE.TXT and libcxx-notice for license terms.
#include <functional>
#include <type_traits>

int live = 0;
struct Callable {
    Callable() { ++live; }
    Callable(const Callable&) { ++live; }
    ~Callable() { --live; }
    int operator()(int n) { return n + 1; }
    int square(int n) const { return n * n; }
};
struct Left { void operator()(int, int, int) & {} };
struct Right { void operator()(int, int, int) && {} };
int plus_one(int n) { return n + 1; }

int main() {
    {
        std::function<int(int)> f = Callable{};
        if (live != 1 || f(3) != 4) return __LINE__;
    }
    if (live) return __LINE__;
    int (*p)(int) = nullptr;
    std::function<int(int)> empty(p);
    if (empty) return __LINE__;
    std::function<void(int)> action(plus_one);
    if (!action) return __LINE__;
    action(7);
    std::function<int(const Callable*, int)> method(&Callable::square);
    Callable value;
    if (method(&value, 5) != 25) return __LINE__;
    using F = std::function<void(int, int, int)>;
    static_assert(std::is_constructible_v<F, Left&> && std::is_constructible_v<F, Left>);
    static_assert(!std::is_constructible_v<F, Right&> && !std::is_constructible_v<F, Right>);
    return 0;
}
